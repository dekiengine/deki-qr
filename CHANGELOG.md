# Changelog

Notable changes to `deki-qr`. Engine and editor changes are in the
[engine changelog](https://github.com/dekiengine/deki-engine/blob/master/CHANGELOG.md).

A package's `minEngine` names the engine version it needs. Before 1.0 a
breaking change bumps the minor across the editor, the engine and every
package together, so a package with no changes of its own is still released
alongside one that has them.

## Unreleased

### Added
- **Reads QR codes from a picture** (`Read`): turned, tilted, mirrored, noisy
  or unevenly lit, in versions 1 to 40.
- **Makes QR codes** (`Make`), in the smallest size that holds the text.
- **Wi-Fi codes** (`ParseWifi`): the network's name and password from the code
  a phone shows to share it.
