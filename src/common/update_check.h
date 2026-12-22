#pragma once

#include <string>

// Small pure helpers for the GitHub release update check.
// Kept free of Win32/UI dependencies so they can be unit tested.

struct AppVersion {
    int major = 0;
    int minor = 0;
    int patch = 0;
};

bool parse_app_version(const char* text, AppVersion* out);
bool version_is_newer(const char* candidate, const AppVersion& current);

// Extract a JSON string value for "key" from a flat GitHub API response body.
bool extract_json_string_value(const std::string& body, const char* key, std::string* out);

// Parse the fields used from /repos/.../releases/latest.
// Returns the normalized version (without leading v) and the release page URL.
bool parse_latest_release(const std::string& body, std::string* version, std::string* url);
