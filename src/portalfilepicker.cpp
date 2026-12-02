// Portal file picker follows Omacut's D-Bus FileChooser pattern (MIT, David Heinemeier Hansson).
#include "portalfilepicker.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QFileInfo>
#include <QUrl>

namespace {

struct PortalFilterRule {
    uint type; // 0 = glob pattern, 1 = MIME type
    QString pattern;
};

struct PortalFilter {
    QString name;
    QList<PortalFilterRule> rules;
};

QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilterRule &rule) {
    arg.beginStructure();
    arg << rule.type << rule.pattern;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilterRule &rule) {
    arg.beginStructure();
    arg >> rule.type >> rule.pattern;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const PortalFilter &filter) {
    arg.beginStructure();
    arg << filter.name << filter.rules;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PortalFilter &filter) {
    arg.beginStructure();
    arg >> filter.name >> filter.rules;
    arg.endStructure();
    return arg;
}

QByteArray toPortalFolder(const QString &dir) {
    if (dir.isEmpty() || !QFileInfo::exists(dir))
        return {};
    QByteArray bytes = QFile::encodeName(dir);
    bytes.append('\0');
    return bytes;
}

} // namespace

Q_DECLARE_METATYPE(PortalFilterRule)
Q_DECLARE_METATYPE(QList<PortalFilterRule>)
Q_DECLARE_METATYPE(PortalFilter)
Q_DECLARE_METATYPE(QList<PortalFilter>)

PortalFilePicker::PortalFilePicker(QObject *parent) : FilePicker(parent) {
    qDBusRegisterMetaType<PortalFilterRule>();
    qDBusRegisterMetaType<QList<PortalFilterRule>>();
    qDBusRegisterMetaType<PortalFilter>();
    qDBusRegisterMetaType<QList<PortalFilter>>();
}

void PortalFilePicker::openFile(const QString &title, const QString &filterName,
                                const QStringList &patterns, const QString &startDir,
                                Callback callback) {
    QVariantMap options;
    options.insert("modal", true);

    if (!patterns.isEmpty()) {
        PortalFilter filter;
        filter.name = filterName;
        for (const QString &pat : patterns)
            filter.rules.append({0u, pat});
        QList<PortalFilter> filters{filter};
        options.insert("filters", QVariant::fromValue(filters));
    }

    const QByteArray folder = toPortalFolder(startDir);
    if (!folder.isEmpty())
        options.insert("current_folder", folder);

    startRequest("OpenFile", title, options, std::move(callback));
}

void PortalFilePicker::openFolder(const QString &title, const QString &startDir,
                                  Callback callback) {
    QVariantMap options;
    options.insert("modal", true);
    options.insert("directory", true);

    const QByteArray folder = toPortalFolder(startDir);
    if (!folder.isEmpty())
        options.insert("current_folder", folder);

    startRequest("OpenFile", title, options, std::move(callback));
}

void PortalFilePicker::saveFile(const QString &title, const QString &suggestedName,
                                const QString &startDir, Callback callback) {
    QVariantMap options;
    options.insert("modal", true);
    if (!suggestedName.isEmpty())
        options.insert("current_name", suggestedName);

    const QByteArray folder = toPortalFolder(startDir);
    if (!folder.isEmpty())
        options.insert("current_folder", folder);

    startRequest("SaveFile", title, options, std::move(callback));
}

void PortalFilePicker::startRequest(const QString &method, const QString &title,
                                    const QVariantMap &options, Callback callback) {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        callback({}, tr("D-Bus session bus is unavailable."));
        return;
    }

    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop", m_activeRequestPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    const QString token = QString("dub_%1_%2").arg(QCoreApplication::applicationPid()).arg(++m_tokenCounter);
    QVariantMap opts = options;
    opts.insert("handle_token", token);

    QString sender = bus.baseService();
    sender.remove(0, 1);
    sender.replace('.', '_');
    const QString expectedPath = QString("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);

    m_activeRequestPath = expectedPath;
    m_pendingCallback = std::move(callback);

    bus.connect("org.freedesktop.portal.Desktop", expectedPath,
                "org.freedesktop.portal.Request", "Response",
                this, SLOT(onPortalResponse(uint,QVariantMap)));

    QDBusInterface iface("org.freedesktop.portal.Desktop",
                         "/org/freedesktop/portal/desktop",
                         "org.freedesktop.portal.FileChooser",
                         bus);
    QDBusReply<QDBusObjectPath> reply = iface.call(method, QString(), title, opts);
    if (!reply.isValid()) {
        bus.disconnect("org.freedesktop.portal.Desktop", expectedPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
        auto cb = std::move(m_pendingCallback);
        m_pendingCallback = nullptr;
        if (cb)
            cb({}, tr("File chooser portal error: %1").arg(reply.error().message()));
        return;
    }

    const QString actualPath = reply.value().path();
    if (actualPath != expectedPath) {
        bus.disconnect("org.freedesktop.portal.Desktop", expectedPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath = actualPath;
        bus.connect("org.freedesktop.portal.Desktop", actualPath,
                    "org.freedesktop.portal.Request", "Response",
                    this, SLOT(onPortalResponse(uint,QVariantMap)));
    }
}

void PortalFilePicker::onPortalResponse(uint response, const QVariantMap &results) {
    auto bus = QDBusConnection::sessionBus();
    if (!m_activeRequestPath.isEmpty()) {
        bus.disconnect("org.freedesktop.portal.Desktop", m_activeRequestPath,
                       "org.freedesktop.portal.Request", "Response",
                       this, SLOT(onPortalResponse(uint,QVariantMap)));
        m_activeRequestPath.clear();
    }

    auto cb = std::move(m_pendingCallback);
    m_pendingCallback = nullptr;
    if (!cb)
        return;

    if (response != 0) {
        cb({}, {});
        return;
    }

    const QStringList uris = results.value("uris").toStringList();
    if (uris.isEmpty()) {
        cb({}, {});
        return;
    }

    cb(QUrl(uris.first()).toLocalFile(), {});
}
