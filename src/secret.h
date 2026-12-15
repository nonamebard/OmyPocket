#pragma once

#include <QByteArray>
#include <QString>

// The connections files hold passwords, so they are encrypted at rest with
// AES-256-GCM keyed to the machine id. The same scheme serves rdp.json and
// vnc.json; the app owns the key and the bar plugin reaches it through the
// CLI (omypocket rdp|vnc export/import), so it never handles the secret.

// XDG state home (~/.local/state), matching the Omarchy shell convention.
QString stateHome();

// The 8-byte magic that marks an encrypted file (a legacy plain-JSON file
// lacks it and is read once, then re-encrypted on the next save).
QByteArray secretMagic();

QByteArray encryptSecret(const QByteArray &plain, QString *error);
QByteArray decryptSecret(const QByteArray &blob, QString *error);
