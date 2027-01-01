#include "automindai/local_model_http_transport.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <mutex>
#include <string_view>

namespace automindai {
namespace {
constexpr std::size_t kMaxRequestBytes = 1024U * 1024U;
constexpr std::size_t kMaxResponseBytes = 4U * 1024U * 1024U;
constexpr std::size_t kMaxUrlBytes = 2048U;

bool is_loopback_url(const std::string& url) {
    if (url.empty() || url.size() > kMaxUrlBytes ||
        url.find_first_of("\r\n\t @#\\") != std::string::npos) return false;

    std::string_view rest;
    if (url.rfind("http://127.0.0.1:", 0) == 0) {
        rest = std::string_view(url).substr(17);
    } else if (url.rfind("http://[::1]:", 0) == 0) {
        rest = std::string_view(url).substr(13);
    } else {
        return false;
    }

    const auto end = rest.find_first_of("/?");
    const auto port_text = rest.substr(0, end);
    if (port_text.empty() || port_text.size() > 5) return false;
    unsigned int port = 0;
    for (const char ch : port_text) {
        if (ch < '0' || ch > '9') return false;
        port = port * 10U + static_cast<unsigned int>(ch - '0');
    }
    if (port == 0 || port > 65535) return false;
    if (end != std::string_view::npos && rest[end] == '?') return false;
    return true;
}

bool valid_headers(const std::vector<std::pair<std::string, std::string>>& headers) {
    if (headers.size() > 32) return false;
    for (const auto& [name, value] : headers) {
        if (name.empty() || name.size() > 128 || value.size() > 8192) return false;
        for (const unsigned char ch : name) {
            if (!(std::isalnum(ch) || ch == '-')) return false;
        }
        for (const unsigned char ch : value) {
            if (ch < 0x20U || ch == 0x7fU) return false;
        }
    }
    return true;
}

struct TransferContext {
    std::string* body{nullptr};
    std::stop_token cancellation;
    bool response_too_large{false};
};

std::size_t receive_body(char* data, std::size_t size, std::size_t count, void* opaque) {
    auto* context = static_cast<TransferContext*>(opaque);
    if (!context || !context->body) return 0;
    if (size != 0 && count > std::numeric_limits<std::size_t>::max() / size) return 0;
    const std::size_t bytes = size * count;
    if (context->cancellation.stop_requested()) return 0;
    if (bytes > kMaxResponseBytes - std::min(context->body->size(), kMaxResponseBytes)) {
        context->response_too_large = true;
        return 0;
    }
    context->body->append(data, bytes);
    return bytes;
}

int progress_callback(void* opaque, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const auto* context = static_cast<const TransferContext*>(opaque);
    return context && context->cancellation.stop_requested() ? 1 : 0;
}

bool initialize_curl() {
    static std::once_flag once;
    static CURLcode result = CURLE_FAILED_INIT;
    std::call_once(once, [] { result = curl_global_init(CURL_GLOBAL_DEFAULT); });
    return result == CURLE_OK;
}
} // namespace

automind::ai::HttpResponse LocalModelHttpTransport::post(
    const automind::ai::HttpRequest& request) {
    return post_cancellable(request, {});
}

automind::ai::HttpResponse LocalModelHttpTransport::post_cancellable(
    const automind::ai::HttpRequest& request, std::stop_token cancellation) {
    if (cancellation.stop_requested()) return {0, {}, "HTTP request cancelled"};
    if (!is_loopback_url(request.url)) {
        return {0, {}, "Local model transport only permits literal loopback HTTP URLs"};
    }
    if (request.body.size() > kMaxRequestBytes) {
        return {0, {}, "Local model request exceeds the 1 MiB safety limit"};
    }
    if (!valid_headers(request.headers)) {
        return {0, {}, "Local model request contains invalid HTTP headers"};
    }
    if (request.timeout.count() <= 0 || request.timeout.count() > 180000) {
        return {0, {}, "Local model request timeout is outside the 1..180000 ms limit"};
    }
    if (!initialize_curl()) return {0, {}, "libcurl initialization failed"};

    CURL* handle = curl_easy_init();
    if (!handle) return {0, {}, "libcurl could not allocate a request handle"};

    curl_slist* header_list = nullptr;
    for (const auto& [name, value] : request.headers) {
        const std::string line = name + ": " + value;
        auto* next = curl_slist_append(header_list, line.c_str());
        if (!next) {
            curl_slist_free_all(header_list);
            curl_easy_cleanup(handle);
            return {0, {}, "Unable to allocate local model HTTP headers"};
        }
        header_list = next;
    }

    std::string response_body;
    TransferContext context{&response_body, cancellation, false};
    char error_buffer[CURL_ERROR_SIZE]{};
    const auto set_option = [&](const CURLoption option, const auto value) {
        return curl_easy_setopt(handle, option, value) == CURLE_OK;
    };
    // These options define the transport's security boundary. Do not proceed
    // when libcurl rejects any of them (including on allocation/configuration
    // failure), otherwise proxy or redirect restrictions could silently differ.
#if LIBCURL_VERSION_NUM >= 0x075500
    // libcurl 7.85+ deprecates the numeric protocol masks. The string options
    // preserve the same HTTP-only boundary without triggering -Werror.
    const bool protocol_policy_configured =
        set_option(CURLOPT_PROTOCOLS_STR, "http") &&
        set_option(CURLOPT_REDIR_PROTOCOLS_STR, "http");
#else
    const bool protocol_policy_configured =
        set_option(CURLOPT_PROTOCOLS, CURLPROTO_HTTP) &&
        set_option(CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP);
#endif
    const bool configured =
        set_option(CURLOPT_ERRORBUFFER, error_buffer) &&
        set_option(CURLOPT_URL, request.url.c_str()) &&
        protocol_policy_configured &&
        set_option(CURLOPT_FOLLOWLOCATION, 0L) &&
        set_option(CURLOPT_MAXREDIRS, 0L) &&
        set_option(CURLOPT_PROXY, "") &&
        set_option(CURLOPT_NOPROXY, "*") &&
        set_option(CURLOPT_NOSIGNAL, 1L) &&
        set_option(CURLOPT_CONNECTTIMEOUT_MS,
                   static_cast<long>(std::min<std::int64_t>(request.timeout.count(), 5000))) &&
        set_option(CURLOPT_TIMEOUT_MS, static_cast<long>(request.timeout.count())) &&
        set_option(CURLOPT_POST, 1L) &&
        set_option(CURLOPT_POSTFIELDS, request.body.data()) &&
        set_option(CURLOPT_POSTFIELDSIZE_LARGE,
                   static_cast<curl_off_t>(request.body.size())) &&
        set_option(CURLOPT_HTTPHEADER, header_list) &&
        set_option(CURLOPT_WRITEFUNCTION, receive_body) &&
        set_option(CURLOPT_WRITEDATA, &context) &&
        set_option(CURLOPT_XFERINFOFUNCTION, progress_callback) &&
        set_option(CURLOPT_XFERINFODATA, &context) &&
        set_option(CURLOPT_NOPROGRESS, 0L);
    if (!configured) {
        curl_slist_free_all(header_list);
        curl_easy_cleanup(handle);
        return {0, {}, "Unable to apply required local model HTTP transport policy"};
    }

    const CURLcode result = curl_easy_perform(handle);
    long status = 0;
    const CURLcode info_result = curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
    std::string error;
    if (info_result != CURLE_OK) {
        status = 0;
        error = "Unable to read local model HTTP response status";
    }
    if (result != CURLE_OK) {
        if (cancellation.stop_requested() || result == CURLE_ABORTED_BY_CALLBACK) {
            error = "HTTP request cancelled";
        } else if (context.response_too_large) {
            error = "Local model response exceeds the 4 MiB safety limit";
        } else {
            error = error_buffer[0] ? error_buffer : curl_easy_strerror(result);
        }
        status = 0;
    }

    curl_slist_free_all(header_list);
    curl_easy_cleanup(handle);
    return {status, std::move(response_body), std::move(error)};
}

} // namespace automindai
