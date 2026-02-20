#pragma once
#include <curl/curl.h>
#include <string>
#include <vector>
#include <iostream>

namespace schichtid {

inline void http_post_json(const std::string& url, const std::string& json_payload, const std::vector<std::string>& headers) {
    CURL* curl = curl_easy_init();
    if (!curl) return;

    struct curl_slist* hs = nullptr;
    for (const auto& h : headers) hs = curl_slist_append(hs, h.c_str());

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_payload.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hs);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 2500L);      // fast fail
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 800L); // fast connect

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        std::cerr << "mail http_post_json failed: " << curl_easy_strerror(res) << "\n";
    }

    curl_slist_free_all(hs);
    curl_easy_cleanup(curl);
}

} // namespace schichtid
