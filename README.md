# Deki QR

QR codes for the Deki Engine: reads them from a picture, such as a camera's, and makes them from text. It knows the codes phones show to share a Wi-Fi network.

It is all in this package, with no library behind it and no driver, so it runs on every platform.

Part of [Deki Engine](https://github.com/dekiengine/deki-engine).

## Reading

```cpp
#include <DekiQr.h>

// One byte a pixel, worked on in place
std::vector<uint8_t> grey = ...;
if (const auto found = DekiQr::Read(grey, width, height))
{
    if (const auto network = DekiQr::ParseWifi(found->text))
    {
        // network->ssid, network->password
    }
}
```

The code can be turned, tilted or mirrored. Each of its squares has to be about 2 pixels wide or more in the picture. `found->corners` says where it is.

`Read` takes a while on a small board: call it from a thread of its own, not while drawing.

## Making

```cpp
if (const auto code = DekiQr::Make("https://dekiengine.com"))
{
    for (int y = 0; y < code->Size(); ++y)
        for (int x = 0; x < code->Size(); ++x)
            if (code->IsDark(x, y))
                ...;
}
```

Leave a white edge of four squares around it, or readers do not find it.

## What it reads and makes

Versions 1 to 40, all four levels of error correction, and text as digits, capitals or bytes. Not kanji mode, Micro QR or rMQR.

## Namespace

Everything lives in `DekiQr`.

## Install

From Deki 0.70: Package Manager in the Deki Editor, or `DekiEditor --packages-add deki-qr <project>`.

## Community

Questions, ideas and what you made with Deki: [the Deki Discord](https://dekiengine.com/discord/).

## License

Apache 2.0. See [LICENSE](LICENSE).

QR Code is a registered trademark of DENSO WAVE INCORPORATED.
