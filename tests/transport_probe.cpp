// Standalone regression test; not installed or shipped in the application RPM.
#include <QCoreApplication>
#include <QEventLoop>
#include <QJSEngine>
#include <QTimer>
#include <QUrl>
#include <QSslConfiguration>
#include <QSslCertificate>
#include <QTextStream>
#include "qmlutils.hh"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("felisttrss-transport-probe"));
    const QStringList args = app.arguments();
    if (args.size() != 3)
        return 2;
    const QUrl url(args.at(1), QUrl::StrictMode);
    if (!url.isValid() || url.host() != QStringLiteral("127.0.0.1") ||
            url.scheme() != QStringLiteral("https"))
        return 2;
    if (args.at(2) != QStringLiteral("-")) {
        const auto certs = QSslCertificate::fromPath(args.at(2));
        if (certs.isEmpty())
            return 2;
        auto config = QSslConfiguration::defaultConfiguration();
        // Trust only this disposable test CA, and only in this process.
        config.setCaCertificates(certs);
        QSslConfiguration::setDefaultConfiguration(config);
    }
    const QString address = QMLUtils::instance()->apiUrl(args.at(1));
    if (address.isEmpty())
        return 2;

    QJSEngine js;
    QJSValue cb = js.evaluate(QStringLiteral(
        "(function(status,type,body,error){ result={status:status,error:error,ok:body==='ok'}; })"));
    js.globalObject().setProperty(QStringLiteral("result"), QJSValue(QJSValue::NullValue));
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        if (js.globalObject().property(QStringLiteral("result")).isObject())
            loop.quit();
    });
    QTimer::singleShot(35000, &loop, &QEventLoop::quit);
    poll.start(20);
    QMLUtils::instance()->apiPost(address, QStringLiteral("{\"op\":\"login\",\"user\":\"dummy\",\"password\":\"dummy\"}"),
                                  QStringLiteral("dummy"), QStringLiteral("dummy"), cb);
    loop.exec();
    const QJSValue result = js.globalObject().property(QStringLiteral("result"));
    if (!result.isObject())
        return 3;
    QTextStream(stdout) << result.property(QStringLiteral("status")).toInt() << " "
                        << result.property(QStringLiteral("error")).toString() << " "
                        << (result.property(QStringLiteral("ok")).toBool() ? "OK" : "NO") << "\n";
    return 0;
}
