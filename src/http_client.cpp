#include "http_client.h"

#include <stdexcept>

namespace {

/**
 * Called by curl each time a chunk of the response arrives.
 * @param data points to the chunk
 * @param size always 1
 * @param count number of bytes in the chunk
 * @param userdata the string we asked curl to pass back to us
 * @return the number of bytes handled
 */
size_t appendToString(char* data, size_t size, size_t count, void* userdata) {
    static_cast<std::string*>(userdata)->append(data, size * count);
    return size * count;
}

/** Performs curl's global setup exactly once per program. */
void initCurlOnce() {
    static const CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (result != CURLE_OK) throw std::runtime_error("Could not initialise curl.");
}

}  // namespace

HttpClient::HttpClient() : curl_(nullptr, &curl_easy_cleanup) {
    initCurlOnce();
    curl_.reset(curl_easy_init());
    if (!curl_) throw std::runtime_error("Could not create a curl handle.");
}

HttpResponse HttpClient::get(const std::string& url, const std::string& header) {
    HttpResponse response;
    CURL* curl = curl_.get();
    curl_easy_reset(curl);  // clears the options but keeps the connection open

    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr, header.c_str()), &curl_slist_free_all);

    // Redirects are deliberately not followed: the header holds the API key and
    // must not be sent on to another site.
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, appendToString);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);  // needed in threaded programs

    const CURLcode result = curl_easy_perform(curl);
    if (result != CURLE_OK)
        throw std::runtime_error(std::string("Network error: ") + curl_easy_strerror(result));

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    curl_off_t retryAfter = 0;
    curl_easy_getinfo(curl, CURLINFO_RETRY_AFTER, &retryAfter);
    response.retryAfter = static_cast<long>(retryAfter);
    return response;
}

std::string HttpClient::encode(const std::string& text) const {
    char* encoded = curl_easy_escape(curl_.get(), text.c_str(), static_cast<int>(text.size()));
    if (!encoded) throw std::runtime_error("Could not encode URL.");
    std::string result(encoded);
    curl_free(encoded);
    return result;
}
