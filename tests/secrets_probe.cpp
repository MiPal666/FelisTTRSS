// Standalone test of the production Settings state machine. Never shipped in RPM.
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QUuid>
#include <Secrets/storesecretrequest.h>
#include <Secrets/storedsecretrequest.h>
#include <Secrets/deletesecretrequest.h>
#include <sys/stat.h>
#include <functional>
#include "settings.hh"

using namespace Sailfish::Secrets;

static QString newId() { return QUuid::createUuid().toString(); }
static Secret::Identifier identifier(const QString &id)
{
    return Secret::Identifier(QStringLiteral("FelisTTRSS-test/account-") + id, QString(),
                              QStringLiteral("org.sailfishos.secrets.plugin.storage.sqlite"));
}

static bool waitUntil(const std::function<bool()> &predicate)
{
    if (predicate()) return true;
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&]() {
        if (predicate()) loop.quit();
    });
    QTimer::singleShot(60000, &loop, &QEventLoop::quit);
    poll.start(20);
    loop.exec();
    return predicate();
}

static bool store(SecretManager &manager, const QString &id)
{
    StoreSecretRequest req;
    req.setManager(&manager);
    Secret secret(identifier(id));
    secret.setType(Secret::TypeBlob);
    secret.setData(QByteArray("disposable fixture"));
    req.setSecretStorageType(StoreSecretRequest::StandaloneDeviceLockSecret);
    req.setDeviceLockUnlockSemantic(SecretManager::DeviceLockKeepUnlocked);
    req.setAccessControlMode(SecretManager::OwnerOnlyMode);
    req.setEncryptionPluginName(QStringLiteral("org.sailfishos.secrets.plugin.encryption.openssl"));
    req.setUserInteractionMode(SecretManager::SystemInteraction);
    req.setSecret(secret);
    req.startRequest();
    return waitUntil([&]() { return req.status() == Request::Finished; }) &&
           req.result().code() == Result::Succeeded;
}

static bool absent(SecretManager &manager, const QString &id)
{
    StoredSecretRequest req;
    req.setManager(&manager);
    req.setIdentifier(identifier(id));
    req.setUserInteractionMode(SecretManager::SystemInteraction);
    req.startRequest();
    return waitUntil([&]() { return req.status() == Request::Finished; }) &&
           req.result().errorCode() == Result::InvalidSecretError;
}

static bool erase(SecretManager &manager, const QString &id)
{
    DeleteSecretRequest req;
    req.setManager(&manager);
    req.setIdentifier(identifier(id));
    req.setUserInteractionMode(SecretManager::SystemInteraction);
    req.startRequest();
    return waitUntil([&]() { return req.status() == Request::Finished; }) &&
           (req.result().code() == Result::Succeeded ||
            req.result().errorCode() == Result::InvalidSecretError);
}

int main(int argc, char **argv)
{
    umask(0077);
    QTemporaryDir root;
    if (!root.isValid()) return 2;
    qputenv("XDG_CONFIG_HOME", root.path().toUtf8());
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("cz.feliscatus.test"));
    app.setApplicationName(QStringLiteral("felisttrss-secrets-probe"));
    const QString file = root.path() + "/cz.feliscatus.test/felisttrss-secrets-probe/felisttrss-secrets-probe.conf";
    if (QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) != root.path())
        return 2;
    Settings *s = Settings::instance();
    QSettings config(file, QSettings::NativeFormat);
    SecretManager manager;
    QStringList cleanup;
    int passed = 0, total = 0;
    auto check = [&](const char *name, bool ok) {
        ++total;
        if (ok) ++passed;
        QTextStream(stdout) << (ok ? "PASS " : "FAIL ") << name << "\n";
        return ok;
    };
    auto load = [&]() {
        s->loadCredentials();
        return waitUntil([&]() { return !s->credentialsBusy(); });
    };
    auto save = [&](const QString &user) {
        s->saveCredentials("https://127.0.0.1", user, "dummy-password", "", "");
        bool ok = waitUntil([&]() { return !s->credentialsBusy(); });
        config.sync();
        for (const char *key : {"activeCredentialId", "pendingCredentialId", "retiredCredentialId"}) {
            const QString id = config.value(key).toString();
            if (!id.isEmpty() && !cleanup.contains(id)) cleanup << id;
        }
        return ok && s->credentialsReady() && s->username() == user;
    };

    // Stop dependent scenarios if the initial service/control path fails.
    bool control = check("empty isolated configuration loads", load() && s->credentialsReady());
    if (control)
        control = check("initial dummy credential stored and verified", save("first"));
    QString active = config.value("activeCredentialId").toString();
    if (control && !active.isEmpty()) {
        const QString old = active;
        bool replaced = save("second");
        active = config.value("activeCredentialId").toString();
        control = check("replacement deletes old secret", replaced && !active.isEmpty() &&
                        active != old && absent(manager, old));
    }
    if (control && !active.isEmpty()) {
        // Simulate process interruption before publishing a verified new ID.
        const QString pending = newId();
        cleanup << pending;
        if (store(manager, pending)) {
            config.setValue("pendingCredentialId", pending);
            config.sync();
            bool loaded = load();
            config.sync();
            check("interrupted pending write cleaned; active preserved",
                  loaded && s->credentialsReady() && s->username() == "second" &&
                  config.value("activeCredentialId").toString() == active &&
                  !config.contains("pendingCredentialId") && absent(manager, pending));
        } else check("pending fixture created", false);

        // Simulate interruption after publishing the new ID, before old cleanup.
        const QString retired = newId();
        cleanup << retired;
        if (store(manager, retired)) {
            config.setValue("retiredCredentialId", retired);
            config.sync();
            bool loaded = load();
            config.sync();
            check("interrupted retired cleanup preserves active",
                  loaded && s->credentialsReady() && s->username() == "second" &&
                  config.value("activeCredentialId").toString() == active &&
                  !config.contains("retiredCredentialId") && absent(manager, retired));
        } else check("retired fixture created", false);

        // Invalid journal must never delete the active secret.
        config.setValue("pendingCredentialId", active);
        config.sync();
        check("journal referring to active ID fails closed",
              load() && !s->credentialsReady() && !s->credentialError().isEmpty());
        config.remove("pendingCredentialId");
        config.sync();
        check("retry after journal repair restores active", load() && s->credentialsReady() &&
              s->username() == "second");

        // A missing active secret must not silently use legacy plaintext.
        const QString missing = newId();
        config.setValue("activeCredentialId", missing);
        config.setValue("username", "legacy-dummy");
        config.setValue("password", "legacy-dummy");
        config.sync();
        check("missing active secret fails closed without legacy fallback",
              load() && !s->credentialsReady() && !s->credentialError().isEmpty() &&
              s->username() != "legacy-dummy");
        config.setValue("activeCredentialId", active);
        config.sync();
        bool loaded = load();
        config.sync();
        check("restored reference loads and removes legacy keys",
              loaded && s->credentialsReady() && s->username() == "second" &&
              !config.contains("username") && !config.contains("password"));
    } else {
        QTextStream(stdout) << "SKIP dependent fault tests: initial control failed\n";
    }

    bool clean = true;
    for (const QString &id : cleanup) {
        if (!erase(manager, id)) {
            clean = false;
            QTextStream(stdout) << "Fixture cleanup failed for test UUID " << id << "\n";
        }
    }
    check("test secrets cleaned", clean);
    QTextStream(stdout) << "RESULT: " << passed << "/" << total << " passed\n";
    return control && passed == total ? 0 : 1;
}
