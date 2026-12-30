/*
 * Release signing public key for the RomsetBOR self-updater.
 * Written by tools/make_release_key.ps1. Leave it empty to keep release
 * signing off: updates then behave exactly as before.
 * Format: 128 hex digits, the X then Y coordinates of the ECDSA P-256 public
 * point (uncompressed, without the leading 04 byte).
 */
#ifndef ROMSETBOR_UPDATE_PUBKEY_H
#define ROMSETBOR_UPDATE_PUBKEY_H

#define SU_RELEASE_PUBKEY_HEX ""

#endif
