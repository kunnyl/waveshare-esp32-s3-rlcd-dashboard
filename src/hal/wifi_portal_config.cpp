#include "wifi_portal_config.h"

#include <cstdlib>
#include <cstring>

namespace {

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string url_decode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '+') {
            out += ' ';
        } else if (in[i] == '%' && i + 2 < in.size()) {
            int hi = hex_digit(in[i + 1]);
            int lo = hex_digit(in[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out += (char)((hi << 4) | lo);
                i += 2;
            } else {
                out += in[i];
            }
        } else {
            out += in[i];
        }
    }
    return out;
}

std::string get_form_value(const std::string& body, const std::string& key) {
    size_t pos = 0;
    while (pos <= body.size()) {
        size_t end = body.find('&', pos);
        if (end == std::string::npos) end = body.size();
        size_t eq = body.find('=', pos);
        if (eq != std::string::npos && eq < end) {
            if (body.compare(pos, eq - pos, key) == 0) {
                return url_decode(body.substr(eq + 1, end - eq - 1));
            }
        }
        if (end == body.size()) break;
        pos = end + 1;
    }
    return "";
}

void copy_field(char* dst, size_t dst_size, const std::string& value) {
    if (dst_size == 0) return;
    strncpy(dst, value.c_str(), dst_size - 1);
    dst[dst_size - 1] = '\0';
}

} // namespace

namespace portal_config {

ApplyResult apply(const std::string& body, DeviceConfig& cfg) {
    const std::string ssid = get_form_value(body, "ssid");
    if (ssid.empty()) {
        return { false, "配置信息不完整", "请至少填写 Wi-Fi 名称。", "提示" };
    }

    const std::string pass = get_form_value(body, "pass");
    const std::string wprov = get_form_value(body, "weather_provider");
    const std::string api_key = get_form_value(body, "api_key");
    const std::string api_host = get_form_value(body, "api_host");
    const std::string city = get_form_value(body, "weather_city");
    const std::string alm_key = get_form_value(body, "alm_key");

    const std::string syno_host = get_form_value(body, "syno_host");
    const std::string syno_port_s = get_form_value(body, "syno_port");
    const std::string syno_user = get_form_value(body, "syno_user");
    const std::string syno_pass = get_form_value(body, "syno_pass");
    const std::string syno_https_s = get_form_value(body, "syno_https");
    const std::string syno_dkport_s = get_form_value(body, "syno_dkport");

    copy_field(cfg.wifiSSID, sizeof(cfg.wifiSSID), ssid);
    if (!pass.empty()) {
        copy_field(cfg.wifiPassword, sizeof(cfg.wifiPassword), pass);
    }

    copy_field(cfg.weatherSource, sizeof(cfg.weatherSource),
               wprov.empty() ? std::string("qweather") : wprov);
    copy_field(cfg.qweatherKey, sizeof(cfg.qweatherKey), api_key);
    copy_field(cfg.qweatherHost, sizeof(cfg.qweatherHost), api_host);
    copy_field(cfg.location, sizeof(cfg.location), city);
    copy_field(cfg.almanacKey, sizeof(cfg.almanacKey), alm_key);

    copy_field(cfg.synoHost, sizeof(cfg.synoHost), syno_host);
    if (!syno_port_s.empty()) {
        cfg.synoPort = (uint16_t)atoi(syno_port_s.c_str());
        if (cfg.synoPort <= 0) cfg.synoPort = 5000;
    }
    copy_field(cfg.synoUser, sizeof(cfg.synoUser), syno_user);
    if (!syno_pass.empty()) {
        copy_field(cfg.synoPasswd, sizeof(cfg.synoPasswd), syno_pass);
    }
    cfg.synoUseHTTPS = (syno_https_s == "1");
    if (!syno_dkport_s.empty()) {
        cfg.synoDockerPort = (uint16_t)atoi(syno_dkport_s.c_str());
    } else {
        cfg.synoDockerPort = 0;
    }

    return { true, nullptr, nullptr, nullptr };
}

} // namespace portal_config
