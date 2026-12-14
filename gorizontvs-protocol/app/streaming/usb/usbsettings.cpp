#include "usbsettings.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QtDebug>
#include <QtGlobal>

#define USB_ENV "GORIZONTVS_USB"

#define USB_MAX_SLOTS 16
#define USB_MAX_RULES 64
#define USB_MAX_INTERFACES 32

static bool fail(QString* error, const QString& text)
{
    if (error != nullptr) {
        *error = text;
    }
    return false;
}

// A whole number within the limits, or the given one when the key is absent
static bool number(const QJsonObject& object, const char* key, int low, int high, int absent, int* value)
{
    QJsonValue found = object.value(QLatin1String(key));
    if (found.isUndefined() || found.isNull()) {
        *value = absent;
        return true;
    }

    double asDouble = found.toDouble(low - 1.0);
    if (!found.isDouble() || asDouble < low || asDouble > high || asDouble != static_cast<int>(asDouble)) {
        return false;
    }

    *value = static_cast<int>(asDouble);
    return true;
}

static bool flag(const QJsonObject& object, const char* key, bool* value)
{
    QJsonValue found = object.value(QLatin1String(key));
    if (found.isUndefined()) {
        *value = false;
        return true;
    }
    if (!found.isBool()) {
        return false;
    }

    *value = found.toBool();
    return true;
}

static bool read(const QByteArray& json, UsbSettings& settings, QString* error)
{
    QJsonParseError parseError;
    QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (!document.isObject()) {
        return fail(error, parseError.error != QJsonParseError::NoError ?
                        parseError.errorString() : QStringLiteral("not an object"));
    }
    QJsonObject root = document.object();

    QJsonValue ports = root.value(QLatin1String("ports"));
    if (!ports.isArray() || ports.toArray().isEmpty() || ports.toArray().size() > USB_MAX_SLOTS) {
        return fail(error, QStringLiteral("\"ports\" is not a list of 1 to %1 ports").arg(USB_MAX_SLOTS));
    }
    const QJsonArray portList = ports.toArray();
    for (const QJsonValue& item : portList) {
        double port = item.toDouble(0);
        if (!item.isDouble() || port < 1 || port > 65535 || port != static_cast<int>(port) ||
                settings.ports.contains(static_cast<quint16>(port))) {
            return fail(error, QStringLiteral("\"ports\" has something that is not a port, or the same port twice"));
        }
        settings.ports.append(static_cast<quint16>(port));
    }

    QJsonValue rules = root.value(QLatin1String("rules"));
    if (!rules.isUndefined()) {
        if (!rules.isArray() || rules.toArray().size() > USB_MAX_RULES) {
            return fail(error, QStringLiteral("\"rules\" is not a list of at most %1 rules").arg(USB_MAX_RULES));
        }
        const QJsonArray ruleList = rules.toArray();
        for (const QJsonValue& item : ruleList) {
            QJsonObject object = item.toObject();
            usbredirfilter_rule rule;
            bool allow = false;
            if (!item.isObject() || !object.value(QLatin1String("allow")).isBool() ||
                    !flag(object, "allow", &allow) ||
                    !number(object, "class", 0, 0xff, -1, &rule.device_class) ||
                    !number(object, "vendor", 0, 0xffff, -1, &rule.vendor_id) ||
                    !number(object, "product", 0, 0xffff, -1, &rule.product_id) ||
                    !number(object, "version", 0, 0xffff, -1, &rule.device_version_bcd)) {
                return fail(error, QStringLiteral("\"rules\" has something that is not a rule"));
            }
            rule.allow = allow ? 1 : 0;
            settings.rules.append(rule);
        }
    }

    if (!flag(root, "default", &settings.defaultAllow) ||
            !flag(root, "existing", &settings.existing) ||
            !flag(root, "new", &settings.fresh)) {
        return fail(error, QStringLiteral("\"default\", \"existing\" and \"new\" are true or false"));
    }

    return true;
}

UsbSettings UsbSettings::parse(const QByteArray& json, QString* error)
{
    UsbSettings settings;
    if (!read(json, settings, error)) {
        return UsbSettings();
    }
    return settings;
}

UsbSettings UsbSettings::fromEnvironment()
{
    static QByteArray s_Text;
    static bool s_TextRead = false;
    if (!s_TextRead) {
        s_TextRead = true;
        s_Text = qgetenv(USB_ENV);
        qunsetenv(USB_ENV);
    }

    if (s_Text.isEmpty()) {
        return UsbSettings();
    }

    QString error;
    UsbSettings settings = parse(s_Text, &error);
    if (!settings.isEnabled()) {
        qWarning() << "USB: devices are not redirected," << USB_ENV << "is not understood:" << error;
    }
    return settings;
}

bool UsbSettings::allows(const UsbDevice& device) const
{
    if (device.isHub() || device.interfaces.size() > USB_MAX_INTERFACES) {
        return false;
    }

    uint8_t classes[USB_MAX_INTERFACES];
    uint8_t subclasses[USB_MAX_INTERFACES];
    uint8_t protocols[USB_MAX_INTERFACES];
    for (int i = 0; i < device.interfaces.size(); i++) {
        classes[i] = device.interfaces[i].cls;
        subclasses[i] = device.interfaces[i].subcls;
        protocols[i] = device.interfaces[i].protocol;
    }

    return usbredirfilter_check(rules.constData(), rules.size(),
                                device.cls, device.subcls, device.protocol,
                                classes, subclasses, protocols, device.interfaces.size(),
                                device.vendor, device.product, device.version,
                                defaultAllow ? usbredirfilter_fl_default_allow : 0) == 0;
}
