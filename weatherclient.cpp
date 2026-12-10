#include "weatherclient.h"

#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>

namespace {
constexpr int kTimeoutMs = 15000;
const char kTagGeocoding[] = "geocoding";
const char kTagWeather[] = "weather";

QString fileKeyForCity(const QString &city)
{
    return QString::fromLatin1(QCryptographicHash::hash(
        city.trimmed().toCaseFolded().toUtf8(), QCryptographicHash::Sha256).toHex());
}
}

WeatherClient::WeatherClient(QObject *parent, const QString &dataRoot)
    : QObject(parent)
    , m_manager(new QNetworkAccessManager(this))
    , m_dataRoot(dataRoot.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : dataRoot)
{
    connect(m_manager, &QNetworkAccessManager::finished,
            this, &WeatherClient::onFinished);
}

QString WeatherClient::cacheDirectory() const
{
    const QString dir = QDir(m_dataRoot).filePath(QStringLiteral("cache"));
    QDir().mkpath(dir);
    return dir;
}

QString WeatherClient::cachePathFor(const QString &city) const
{
    return QDir(cacheDirectory()).filePath(fileKeyForCity(city) +
QStringLiteral(".json"));
}

QNetworkRequest WeatherClient::makeRequest(const QUrl &url, const QString &tag)
const
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "WeatherDiary/1.0 (educational project)");
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(kTimeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    // Метка этапа: по ней общий обработчик понимает, какой это ответ.
    request.setAttribute(QNetworkRequest::User, tag);
    return request;
}

void WeatherClient::requestWeather(const QString &city)
{
    const QString trimmed = city.trimmed();
    if (trimmed.isEmpty()) {
        emit requestFailed(QStringLiteral("Не указан город"));
        return;
    }

    if (m_pending) {
        emit logLine(QStringLiteral("[HTTP] предыдущий запрос отменён"));
        auto *previous = m_pending.data();
        m_pending.clear();
        previous->abort();
    }

    m_requestedCity = trimmed;
    startGeocoding(trimmed);
}

void WeatherClient::startGeocoding(const QString &city)
{
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("name"), city);
    query.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("language"), QStringLiteral("ru"));
    query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(query);

    emit stageChanged(QStringLiteral("Поиск координат города"));
    emit logLine(QStringLiteral("[HTTP] GET %1").arg(url.toString()));
    m_pending = m_manager->get(makeRequest(url, QLatin1String(kTagGeocoding)));
}

void WeatherClient::startWeather(const Place &place)
{
    m_place = place;

    QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
    QUrlQuery query;
    // Координаты форматируются с точкой: региональная запятая сломала бы параметр.
    query.addQueryItem(QStringLiteral("latitude"),
QString::number(place.latitude, 'f', 4));
    query.addQueryItem(QStringLiteral("longitude"),
QString::number(place.longitude, 'f', 4));
    query.addQueryItem(QStringLiteral("current"),
                       QStringLiteral("temperature_2m,relative_humidity_2m,apparent_temperature,"
                                      "pressure_msl,wind_speed_10m,weather_code")
);
    query.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    query.addQueryItem(QStringLiteral("wind_speed_unit"), QStringLiteral("ms"));
    url.setQuery(query);

    emit stageChanged(QStringLiteral("Запрос текущей погоды"));
    emit logLine(QStringLiteral("[HTTP] GET %1").arg(url.toString()));
    m_pending = m_manager->get(makeRequest(url, QLatin1String(kTagWeather)));
}

void WeatherClient::onFinished(QNetworkReply *reply)
{
    if (!reply)
        return;
    reply->deleteLater();          // ответ принадлежит нам и должен быть освобождён
    if (m_pending != reply)
        return;
    m_pending.clear();

    const QString tag = reply->request().attribute(QNetworkRequest::User).toString();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();

    emit logLine(QStringLiteral("[HTTP] этап %1: код %2, тело %3 байт")
                 .arg(tag).arg(status).arg(body.size()));

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        const QString reason = reply->error() != QNetworkReply::NoError
            ? QStringLiteral("Сеть недоступна или запрос прерван: %1").arg(reply->errorString())
            : QStringLiteral("Ответ не разобран как JSON: %1").arg(parseError.errorString());
        emit requestFailed(reason);
        return;
    }

    const QJsonObject root = document.object();

    if (tag == QLatin1String(kTagGeocoding)) {
        QString problem;
        const Place place = Place::fromSearchJson(root, &problem);
        if (!place.valid) {
            emit requestFailed(problem);
            return;
        }
        emit logLine(QStringLiteral("[GEO] %1 → широта %2, долгота %3")
                     .arg(place.display()).arg(place.latitude).arg(place.longitude));
        startWeather(place);       // второй запрос запускается отсюда, а не подряд
        return;
    }

    if (tag == QLatin1String(kTagWeather)) {
        QString problem;
        const WeatherData data = WeatherData::fromApiJson(root, m_place,
&problem);
        if (!data.valid) {
            emit requestFailed(problem);
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            emit requestFailed(QStringLiteral("Запрос завершился с ошибкой: %1")
                               .arg(reply->errorString()));
            return;
        }
        saveToCache(m_requestedCity, root, m_place);
        emit logLine(QStringLiteral("[PARSE] %1").arg(data.summary()));
        emit stageChanged(QStringLiteral("Готово"));
        emit weatherReceived(data, false);
        return;
    }

    emit requestFailed(QStringLiteral("Ответ не распознан: неизвестная метка этапа"));
}

void WeatherClient::saveToCache(const QString &city, const QJsonObject &payload,
const Place &place)
{
    QJsonObject placeObject;
    placeObject[QStringLiteral("name")] = place.name;
    placeObject[QStringLiteral("country")] = place.country;
    placeObject[QStringLiteral("region")] = place.region;
    placeObject[QStringLiteral("latitude")] = place.latitude;
    placeObject[QStringLiteral("longitude")] = place.longitude;

    QJsonObject wrapper;
    wrapper[QStringLiteral("savedAt")] =
QDateTime::currentDateTime().toString(Qt::ISODate);
    wrapper[QStringLiteral("city")] = city;
    wrapper[QStringLiteral("place")] = placeObject;
    wrapper[QStringLiteral("payload")] = payload;

    QSaveFile file(cachePathFor(city));
    if (!file.open(QIODevice::WriteOnly)) {
        emit logLine(QStringLiteral("[CACHE] не удалось открыть файл: %1").arg(file.errorString()));
        return;
    }
    const QByteArray bytes =
QJsonDocument(wrapper).toJson(QJsonDocument::Compact);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        emit logLine(QStringLiteral("[CACHE] запись не завершена: %1").arg(file.errorString()));
        return;
    }
    emit logLine(QStringLiteral("[CACHE] сохранено %1 байт для города %2").arg(bytes.size()).arg(city));
}

bool WeatherClient::loadFromCache(const QString &city, WeatherData *data, QString
*error,
                                  QDateTime *savedAt)
{
    QFile file(cachePathFor(city));
    if (!file.exists()) {
        if (error)
            *error = QStringLiteral("Сохранённых данных для города %1 нет").arg(city);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Не удалось открыть кэш: %1").arg(file.errorString());
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(),
&parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        if (error)
            *error = QStringLiteral("Кэш повреждён: %1").arg(parseError.errorString());
        return false;
    }

    const QJsonObject wrapper = document.object();
    const QJsonObject placeObject =
wrapper.value(QStringLiteral("place")).toObject();

    Place place;
    place.name = placeObject.value(QStringLiteral("name")).toString();
    place.country = placeObject.value(QStringLiteral("country")).toString();
    place.region = placeObject.value(QStringLiteral("region")).toString();
    place.latitude = placeObject.value(QStringLiteral("latitude")).toDouble();
    place.longitude = placeObject.value(QStringLiteral("longitude")).toDouble();
    place.valid = true;

    QString problem;
    const WeatherData parsed = WeatherData::fromApiJson(
        wrapper.value(QStringLiteral("payload")).toObject(), place, &problem);
    if (!parsed.valid) {
        if (error)
            *error = QStringLiteral("Кэш не содержит пригодных данных: %1").arg(problem);
        return false;
    }

    const QDateTime stamp = QDateTime::fromString(
        wrapper.value(QStringLiteral("savedAt")).toString(), Qt::ISODate);
    if (savedAt)
        *savedAt = stamp;
    if (data)
        *data = parsed;

    const qint64 age = stamp.isValid() ?
stamp.secsTo(QDateTime::currentDateTime()) : -1;
    emit logLine(QStringLiteral("[CACHE] прочитан кэш города %1, возраст %2 с").arg(city).arg(age));
    return true;
}
