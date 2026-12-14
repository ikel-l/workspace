#pragma once

#include <QSslConfiguration>
#include <QSslCertificate>
#include <QSslKey>
#include <QSettings>

class IdentityManager
{
public:
    QString
    getUniqueId();

    QByteArray
    getCertificate();

    QByteArray
    getPrivateKey();

    QSslConfiguration
    getSslConfig();

    // Managed identity: the GorizontVS launcher puts the client certificate (client.pem), its
    // private key (client.key) and the certificate of the host (server.pem) into
    // <GORIZONTVS_PROFILE_DIR>/identity before it starts us. The host already trusts that
    // client certificate, so it is used as is and the host is treated as paired: there is
    // no pairing handshake and no PIN.
    bool
    isManaged() const;

    // Certificate of the host to pin, null unless the identity is managed
    QSslCertificate
    getManagedServerCert() const;

    static
    IdentityManager*
    get();

private:
    IdentityManager();

    QSslCertificate
    getSslCertificate();

    QSslKey
    getSslKey();

    void
    createCredentials(QSettings& settings);

    bool
    loadManagedIdentity();

    // Initialized in constructor
    QByteArray m_CachedPrivateKey;
    QByteArray m_CachedPemCert;
    bool m_Managed;
    QSslCertificate m_ManagedServerCert;

    // Lazy initialized
    QString m_CachedUniqueId;
    QSslCertificate m_CachedSslCert;
    QSslKey m_CachedSslKey;

    static IdentityManager* s_Im;
};
