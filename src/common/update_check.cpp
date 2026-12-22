#include "update_check.h"

#include <cstdlib>
#include <cstring>

bool parse_app_version(const char* text, AppVersion* out)
{
    if (!text || !out)
        return false;
    while (*text == ' ' || *text == 'v' || *text == 'V')
        text++;
    char* end = nullptr;
    long major = strtol(text, &end, 10);
    if (end == text || *end != '.')
        return false;
    text = end + 1;
    long minor = strtol(text, &end, 10);
    if (end == text || *end != '.')
        return false;
    text = end + 1;
    long patch = strtol(text, &end, 10);
    if (end == text)
        return false;
    if (major < 0 || minor < 0 || patch < 0)
        return false;
    out->major = (int)major;
    out->minor = (int)minor;
    out->patch = (int)patch;
    return true;
}

bool version_is_newer(const char* candidate, const AppVersion& current)
{
    AppVersion latest;
    if (!parse_app_version(candidate, &latest))
        return false;
    if (latest.major != current.major)
        return latest.major > current.major;
    if (latest.minor != current.minor)
        return latest.minor > current.minor;
    return latest.patch > current.patch;
}

bool extract_json_string_value(const std::string& body, const char* key, std::string* out)
{
    if (!key || !out)
        return false;
    std::string pattern = std::string("\"") + key + "\"";
    size_t pos = body.find(pattern);
    if (pos == std::string::npos)
        return false;
    pos = body.find(':', pos + pattern.size());
    if (pos == std::string::npos)
        return false;
    pos++;
    while (pos < body.size() &&
           (body[pos] == ' ' || body[pos] == '\t' || body[pos] == '\r' || body[pos] == '\n'))
        pos++;
    if (pos >= body.size() || body[pos] != '"')
        return false;
    pos++;
    std::string result;
    while (pos < body.size()) {
        char c = body[pos++];
        if (c == '"') {
            *out = result;
            return true;
        }
        if (c == '\\' && pos < body.size()) {
            char esc = body[pos++];
            if (esc == 'n') result.push_back('\n');
            else if (esc == 'r') result.push_back('\r');
            else if (esc == 't') result.push_back('\t');
            else if (esc == 'u') {
                if (pos + 4 <= body.size())
                    pos += 4;
            } else {
                result.push_back(esc);
            }
        } else {
            result.push_back(c);
        }
    }
    return false;
}

bool parse_latest_release(const std::string& body, std::string* version, std::string* url)
{
    if (!version || !url)
        return false;
    std::string tag, release_url;
    if (!extract_json_string_value(body, "tag_name", &tag))
        return false;
    if (!extract_json_string_value(body, "html_url", &release_url))
        return false;
    if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V'))
        tag.erase(0, 1);
    AppVersion parsed;
    if (!parse_app_version(tag.c_str(), &parsed))
        return false;
    if (release_url.rfind("https://github.com/LightSuite/LightAPO/releases/", 0) != 0)
        return false;
    *version = tag;
    *url = release_url;
    return true;
}
