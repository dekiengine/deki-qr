#include "DekiQr.h"

namespace DekiQr
{

namespace
{
// One field's value, up to its semicolon, which is taken too. A backslash
// says that the character after it is the value's own.
std::string TakeValue(std::string_view& text)
{
    std::string value;
    while (!text.empty() && text.front() != ';')
    {
        if (text.front() == '\\' && text.size() > 1)
        {
            text.remove_prefix(1);
        }
        value += text.front();
        text.remove_prefix(1);
    }
    if (!text.empty())
    {
        text.remove_prefix(1);
    }
    return value;
}
}  // namespace

std::optional<WifiNetwork> ParseWifi(std::string_view text)
{
    constexpr std::string_view kStart = "WIFI:";
    if (!text.starts_with(kStart))
    {
        return std::nullopt;
    }
    text.remove_prefix(kStart.size());
    WifiNetwork network;
    bool open = false;
    while (!text.empty() && text.front() != ';')
    {
        const size_t colon = text.find(':');
        if (colon == std::string_view::npos)
        {
            return std::nullopt;
        }
        const std::string_view name = text.substr(0, colon);
        text.remove_prefix(colon + 1);
        std::string value = TakeValue(text);
        if (name == "S")
        {
            network.ssid = std::move(value);
        }
        else if (name == "P")
        {
            network.password = std::move(value);
        }
        else if (name == "T")
        {
            open = value == "nopass";
        }
        else if (name == "H")
        {
            network.hidden = value == "true";
        }
    }
    if (network.ssid.empty())
    {
        return std::nullopt;
    }
    if (open)
    {
        network.password.clear();
    }
    return network;
}

}  // namespace DekiQr
