/**
 * @file http_client.h
 * A small wrapper around libcurl.
 */
#pragma once

#include <memory>
#include <string>

#include <curl/curl.h>

struct HttpResponse {
    long status = 0;      ///< HTTP status code, e.g. 200
    std::string body;
    long retryAfter = 0;  ///< seconds the server asked us to wait, or 0
};

/**
 * Sends GET requests, reusing one connection.
 *
 * Opening an HTTPS connection takes several network round trips, so keeping a
 * single curl handle alive is much faster than creating one per request.
 * Not thread-safe: use one HttpClient per thread.
 */
class HttpClient {
public:
    HttpClient();

    /**
     * @param header one extra header line, e.g. "X-Riot-Token: abc"
     * @throws std::runtime_error if no response arrives (e.g. no internet).
     */
    HttpResponse get(const std::string& url, const std::string& header);

    /** Percent-encodes text for use in a URL, so "A B" becomes "A%20B". */
    std::string encode(const std::string& text) const;

private:
    // unique_ptr calls curl_easy_cleanup automatically, even after an exception.
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl_;
};
