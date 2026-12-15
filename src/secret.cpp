#include "secret.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSysInfo>

#include <openssl/evp.h>
#include <openssl/rand.h>

// "OmyPocket connections v01" — a format marker, not a name. Both rdp.json
// and vnc.json use it; it only tells "this is encrypted, not legacy JSON".
static const QByteArray kMagic = QByteArrayLiteral("OMPRDP01");
static const QByteArray kAad = QByteArrayLiteral("omypocket-rdp-v1");

QString stateHome()
{
    const QByteArray xdg = qgetenv("XDG_STATE_HOME");
    if (!xdg.isEmpty())
        return QString::fromLocal8Bit(xdg);
    return QDir::homePath() + QStringLiteral("/.local/state");
}

QByteArray secretMagic()
{
    return kMagic;
}

static QByteArray deriveKey()
{
    QByteArray machine;
    QFile idFile(QStringLiteral("/etc/machine-id"));
    if (idFile.open(QIODevice::ReadOnly))
        machine = idFile.readAll().trimmed();
    if (machine.isEmpty())
        machine = QSysInfo::machineUniqueId();
    const QByteArray material = kAad + QByteArrayLiteral(":") + machine;
    return QCryptographicHash::hash(material, QCryptographicHash::Sha256);
}

QByteArray encryptSecret(const QByteArray &plain, QString *error)
{
    unsigned char nonce[12];
    if (RAND_bytes(nonce, sizeof nonce) != 1) {
        if (error)
            *error = QStringLiteral("the system has no random source");
        return {};
    }
    const QByteArray key = deriveKey();
    EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
    if (!context) {
        if (error)
            *error = QStringLiteral("could not initialize encryption");
        return {};
    }
    QByteArray out(plain.size() + 16, Qt::Uninitialized);
    int written = 0;
    int total = 0;
    bool ok = true;
    if (EVP_EncryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) != 1
        || EVP_EncryptInit_ex(context, nullptr, nullptr,
                              reinterpret_cast<const unsigned char *>(key.constData()), nonce) != 1
        || EVP_EncryptUpdate(context, nullptr, &written,
                             reinterpret_cast<const unsigned char *>(kAad.constData()), int(kAad.size())) != 1
        || EVP_EncryptUpdate(context, reinterpret_cast<unsigned char *>(out.data()), &written,
                             reinterpret_cast<const unsigned char *>(plain.constData()), int(plain.size())) != 1)
        ok = false;
    total = written;
    if (ok && EVP_EncryptFinal_ex(context, reinterpret_cast<unsigned char *>(out.data()) + total, &written) != 1)
        ok = false;
    total += written;
    if (ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_GET_TAG, 16,
                                  reinterpret_cast<unsigned char *>(out.data()) + total) != 1)
        ok = false;
    EVP_CIPHER_CTX_free(context);
    if (!ok) {
        if (error)
            *error = QStringLiteral("could not encrypt the connections");
        return {};
    }
    out.resize(total + 16);
    QByteArray result;
    result.reserve(kMagic.size() + 12 + out.size());
    result.append(kMagic);
    result.append(reinterpret_cast<const char *>(nonce), 12);
    result.append(out);
    return result;
}

QByteArray decryptSecret(const QByteArray &blob, QString *error)
{
    if (blob.size() < kMagic.size() + 12 + 16) {
        if (error)
            *error = QStringLiteral("the saved connections are too short");
        return {};
    }
    const QByteArray key = deriveKey();
    const unsigned char *nonce = reinterpret_cast<const unsigned char *>(blob.constData()) + kMagic.size();
    const unsigned char *cipher = nonce + 12;
    const int cipherLength = blob.size() - kMagic.size() - 12 - 16;
    const unsigned char *tag = cipher + cipherLength;

    EVP_CIPHER_CTX *context = EVP_CIPHER_CTX_new();
    if (!context) {
        if (error)
            *error = QStringLiteral("could not initialize decryption");
        return {};
    }
    QByteArray out(cipherLength, Qt::Uninitialized);
    int written = 0;
    int total = 0;
    bool ok = true;
    if (EVP_DecryptInit_ex(context, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) != 1
        || EVP_DecryptInit_ex(context, nullptr, nullptr,
                              reinterpret_cast<const unsigned char *>(key.constData()), nonce) != 1
        || EVP_DecryptUpdate(context, nullptr, &written,
                             reinterpret_cast<const unsigned char *>(kAad.constData()), int(kAad.size())) != 1
        || EVP_DecryptUpdate(context, reinterpret_cast<unsigned char *>(out.data()), &written, cipher, cipherLength) != 1)
        ok = false;
    total = written;
    if (ok && EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_GCM_SET_TAG, 16, const_cast<unsigned char *>(tag)) != 1)
        ok = false;
    if (ok && EVP_DecryptFinal_ex(context, reinterpret_cast<unsigned char *>(out.data()) + total, &written) != 1)
        ok = false;
    total += written;
    EVP_CIPHER_CTX_free(context);
    if (!ok) {
        if (error)
            *error = QStringLiteral("the saved connections cannot be decrypted");
        return {};
    }
    out.resize(total);
    return out;
}
