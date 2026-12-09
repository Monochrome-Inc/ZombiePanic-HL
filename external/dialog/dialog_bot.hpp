// Dialog Bot SDK — header-only by default, 32-bit and 64-bit compatible.
// Copyright (c) 2026 Johan Ehrendahl. All rights reserved.
//
// Pick a transport before including this header:
//
//   1. DIALOG_BOT_USE_HTTPLIB (default when httplib.h is available)
//      Requires httplib.h + nlohmann/json.hpp (vcpkg is one way to get them).
//      This is the only transport that supports onMessage()/gateway events.
//
//   2. DIALOG_BOT_USE_WINHTTP
//      Windows-only, no vcpkg and no httplib needed. WinHTTP is part of Windows;
//      link with winhttp.lib (the header does it for MSVC). Still requires the
//      header-only nlohmann/json.hpp for JSON. 32/64-bit friendly.
//
//   3. DIALOG_BOT_USE_STATIC
//      No third-party headers at all except nlohmann/json.hpp. Link against
//      dialog_bot.lib (sdk/lib/win32 or sdk/lib/x64) with dialog_bot_c.h.
//
// Example (any transport):
//   #include "dialog_bot.hpp"
//   dialog::Bot bot("chat.wuffesan.com", "YOUR_BOT_TOKEN");
//   dialog::App app = bot.app();
//   auto channels = bot.channels("753...");
//   bot.sendMessage("753...", "Hello from C++!");
//
// Full docs: https://chat.wuffesan.com/docs

#pragma once
#include <cctype>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <algorithm>
#include <chrono>
#include <thread>
#include <type_traits>
#include <utility>

// By default the SDK carries its own tiny JSON implementation, so old games
// and mods don't have to upgrade their JSON library. Define
// DIALOG_BOT_USE_NLOHMANN to use nlohmann::json instead.
#if defined(DIALOG_BOT_USE_NLOHMANN)
  #include <nlohmann/json.hpp>
#else
  #include "dialog_json.hpp"
#endif

#if defined(DIALOG_BOT_USE_STATIC) && !defined(DIALOG_BOT_STATIC)
  #define DIALOG_BOT_STATIC 1
#endif

#if !defined(DIALOG_BOT_USE_WINHTTP) && !defined(DIALOG_BOT_USE_STATIC)
  #if defined(__has_include)
    #if __has_include(<httplib.h>)
      #define DIALOG_BOT_USE_HTTPLIB 1
    #endif
  #endif
  #if !defined(DIALOG_BOT_USE_HTTPLIB)
    #error "No HTTP transport selected. Define DIALOG_BOT_USE_WINHTTP, DIALOG_BOT_USE_STATIC, or provide httplib.h."
  #endif
#endif

#if defined(DIALOG_BOT_USE_WINHTTP)
  #include <windows.h>
  #include <winhttp.h>
  #pragma comment(lib, "winhttp.lib")
#elif defined(DIALOG_BOT_USE_STATIC)
  #include "dialog_bot_c.h"
#elif defined(DIALOG_BOT_USE_HTTPLIB)
  #include <httplib.h>
#endif

namespace dialog {

#if defined(DIALOG_BOT_USE_NLOHMANN)
using json = nlohmann::json;
#endif

// Return true to send the response back to the chat, false to stay silent.
// response may contain: message, modal, embed { title, description, fields,
// image, buttons: [{ id, label, style }] }.
using CommandCallback = std::function<bool(const json&, json&)>;
using ButtonCallback = std::function<bool(const json&, json&)>;

// A light snapshot of an app's state. `isRunning()` reflects whether the bot
// gateway is currently connected; `getAuthKey()` is the local Fugi auth key
// granted by the Dialog desktop client (empty until AuthUser is called).
class App {
public:
    App(std::string appId, std::string name, bool running, std::string authKey = "")
        : appId_(std::move(appId)), name_(std::move(name)),
          running_(running), authKey_(std::move(authKey)) {}

    const std::string& appId() const { return appId_; }
    const std::string& name() const { return name_; }
    bool isRunning() const { return running_; }
    bool IsRunning() const { return running_; }
    const std::string& getAuthKey() const { return authKey_; }
    const std::string& GetAuthKey() const { return authKey_; }

private:
    std::string appId_, name_, authKey_;
    bool running_;
};

class Bot {
public:
    Bot(std::string host, std::string token, bool https = true)
        : host_(std::move(host)), token_(std::move(token)), https_(https) {}

    const std::string& token() const { return token_; }

    // Returns a JSON object (or { "error": "..." } on transport failure).
    json request(const std::string& method, const std::string& path,
                 const json& body = json::object()) {
        std::string payload = body.is_null() ? "" : body.dump();
        std::string response = transport(method, path, payload);
        try { return json::parse(response); }
        catch (...) { return objectOf({{"error", "Invalid JSON response"}}); }
    }

    // Fetch the app record for this token: connection state and installations.
    App app(const std::string &appid) {
        json d = request("GET", "/api/dev/app");
        json a = d.value("app", json::object());
		appId_ = a.value("appId", appid);
        return App(appId_, a.value("name", ""),
                   a.value("connected", false) == true, authKey_);
    }

    // Authenticate a local/Fugi key granted by the desktop client.
    void AuthUser(const std::string& key) { authKey_ = key; }
    void authUser(const std::string& key) { authKey_ = key; }

    // Register a versioned gateway callback, e.g. ("v2", "voice_state", fn).
    void listenToCallback(const std::string& version, const std::string& event,
                          std::function<void(const json&)> callback) {
        callbacks_[version][event] = std::move(callback);
    }
    void useVersion(const std::string& version) { version_ = version; }

    // Get a Fugi auth key from the local desktop client. Local C++ clients are
    // granted silently (no confirmation dialog); browser apps using POST are
    // still shown the consent prompt. The key is stored for later local calls.
    std::string getClientKey(const std::string& appName = "Dialog Bot") {
        json response = json::parse(localRequest("GET",
            "/fugi/auth?appName=" + encode(appName), json::object().dump()));
        std::string key = response.value("key", std::string(""));
        if (!key.empty()) authKey_ = key;
        return key;
    }

    // Identity of the local signed-in client (username, display name,
    // avatar and banner URLs). Requires a granted Fugi key.
    json getClient() {
        return json::parse(postLocal("/fugi/client?key=" + encode(authKey_), json::object().dump()));
    }

    json me() { return request("GET", "/api/dev/me"); }
    json servers() { return request("GET", "/api/dev/servers"); }
    json channels(const std::string& serverId) {
        return request("GET", "/api/dev/channels?serverId=" + encode(serverId));
    }
    json messages(const std::string& channelId, int limit = 50) {
        return request("GET", "/api/dev/messages?channelId=" + encode(channelId)
            + "&limit=" + std::to_string(limit));
    }
    json sendMessage(const std::string& channelId, const std::string& content,
                     const std::string& replyToId = "") {
        json body = objectOf({{"channelId", channelId}, {"content", content}});
        if (!replyToId.empty()) body["replyToId"] = replyToId;
        return request("POST", "/api/dev/messages", body);
    }
    json react(const std::string& messageId, const std::string& emoji) {
        return request("POST", "/api/dev/messages/" + messageId + "/reactions", objectOf({{"emoji", emoji}}));
    }
    json setActivity(const json& value) {
        // A game closing should clear presence, not publish a "clear" object.
        if (value.contains("clear") && value["clear"].get<bool>(false)) return clearActivity();
        if (value.contains("activity")) {
            const json& inner = value["activity"];
            if (inner.is_object() && inner.contains("clear") && inner["clear"].get<bool>(false))
                return clearActivity();
        }
        // Accept either a full dev-API body { activity: {...} } or just the
        // activity object itself, which is what game/mod code naturally builds.
        if (!authKey_.empty()) {
            // With a granted Fugi key the activity belongs to the local user,
            // not to the bot account. Go through the desktop client's bridge.
			json localBody = objectOf({ { "activity", value.value("activity", value) },
                                       {"appId", appId_}});
            return json::parse(postLocal("/fugi/activity?key=" + encode(authKey_), localBody.dump()));
        }
		return request("POST", "/api/dev/activity", value);
    }
    json clearActivity() {
        // With a Fugi key the activity belongs to the local user, so clearing
        // must go through the bridge - not the bot's own dev endpoint.
        if (!authKey_.empty()) {
            return json::parse(postLocal("/fugi/activity?key=" + encode(authKey_),
                objectOf({{"clear", true}, {"appId", appId_}}).dump()));
        }
        return request("POST", "/api/dev/activity", objectOf({{"clear", true}}));
    }
    // Tell the client this app is still alive. Call every <1.5s, or let run()
    // do it automatically. Activity expires ~1.5s after the last heartbeat.
    json NotifyAppClient() {
        if (!authKey_.empty()) {
            return json::parse(postLocal("/fugi/activity/keepalive?key=" + encode(authKey_),
                objectOf({{"appId", appId_}}).dump()));
        }
        return request("POST", "/api/dev/activity/keepalive", json::object());
    }
    json notifyAppClient() { return NotifyAppClient(); }
    json setCommands(const json& commands) {
        return request("POST", "/api/dev/commands", objectOf({{"commands", commands}}));
    }

    // Registers a command locally and with Dialog. The callback receives the
    // invocation data and fills `response`; returning true sends it to chat.
    void registerCommand(const std::string& name, const std::string& description,
                         CommandCallback callback) {
        std::string bare = name.empty() ? "" : (name[0] == '/' ? name.substr(1) : name);
        if (bare.empty()) return;
        commandCallbacks_[lower(bare)] = std::move(callback);
        commandDescriptions_[lower(bare)] = description;
        json commands = json::array();
        for (const auto& entry : commandDescriptions_) {
            json c = objectOf({{"name", "/" + entry.first}, {"description", entry.second}});
            commands[commands.size()] = c;
        }
        setCommands(commands);
    }

    // Called when a user presses a button from a command response/embed.
    void registerButton(const std::string& id, ButtonCallback callback) {
        buttonCallbacks_[id] = std::move(callback);
    }

    // Poll for command/button invocations and dispatch registered callbacks.
    // Blocks until stop() is called from another thread.
    void run(int intervalMs = 500) {
        running_ = true;
        while (running_) {
            // Keeps bot presence alive too; with a Fugi key this routes to the
            // local user's activity through the desktop bridge.
            NotifyAppClient();
            json d = request("GET", "/api/dev/events");
            for (size_t i = 0; i < d["events"].size(); ++i) {
                json event = d["events"][i];
                std::string type = event.value("type", "");
                json response = json::object();
                bool send = false;
                if (type == "command") {
                    std::string name = lower(event.value("command", ""));
                    if (!name.empty() && name[0] == '/') name.erase(name.begin());
                    auto it = commandCallbacks_.find(name);
                    if (it != commandCallbacks_.end() && it->second) send = it->second(event["data"], response);
                } else if (type == "button") {
                    auto it = buttonCallbacks_.find(event.value("buttonId", ""));
                    if (it != buttonCallbacks_.end() && it->second) send = it->second(event["data"], response);
                }
                if (send) {
                    json body = objectOf({
                        {"messageId", event.value("messageId", "")},
                        {"channelId", event.value("channelId", "")},
                        {"response", response},
                    });
                    request("POST", "/api/dev/commands/respond", body);
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
        }
    }
    void stop() { running_ = false; }

private:
    static std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    // Gateway events are available with the httplib transport. The WinHTTP and
    // static transports are REST-only; use a C++ HTTP library of your choice or
    // the static event API in a future SDK release.
#if defined(DIALOG_BOT_USE_HTTPLIB)
    void onMessage(std::function<void(const json&)> raw = nullptr) {
        std::string scheme = https_ ? "wss" : "ws";
        std::string url = scheme + "://" + host_ + "/api/ws?token=" + encode(token_);
        httplib::ws::WebSocketClient client(url);
        client.set_read_timeout(30);
        if (!client.connect()) throw std::runtime_error("Could not connect to Dialog gateway");
        while (client.is_open()) {
            std::string msg;
            auto result = client.read(msg);
            if (result == httplib::ws::Fail) break;
            if (result == httplib::ws::Timeout) continue;
            try {
                json event = json::parse(msg);
                if (raw) raw(event);
                std::string type = event.value("type", "");
                auto vi = callbacks_.find(version_);
                if (vi != callbacks_.end()) {
                    auto ci = vi->second.find(type);
                    if (ci != vi->second.end() && ci->second) ci->second(event);
                }
            } catch (...) { /* ignore malformed events */ }
        }
    }
#else
    void onMessage(std::function<void(const json&)> = nullptr) {
        (void)callbacks_;
        throw std::runtime_error("Gateway events require DIALOG_BOT_USE_HTTPLIB");
    }
#endif

private:
    static json objectOf(std::initializer_list<std::pair<std::string, json>> items) {
        json out = json::object();
        for (const auto& item : items) out[item.first] = item.second;
        return out;
    }

    std::string transport(const std::string& method, const std::string& path,
                          const std::string& payload) {
#if defined(DIALOG_BOT_USE_STATIC)
        DialogBotHandle bot = dialog_bot_create(host_.c_str(), token_.c_str(), https_ ? 1 : 0);
        if (!bot) return R"({"error":"Could not create bot"})";
        char* out = dialog_bot_request(bot, method.c_str(), path.c_str(), payload.c_str());
        std::string result = out ? out : R"({"error":"Empty response"})";
        dialog_bot_free(out);
        dialog_bot_destroy(bot);
        return result;
#elif defined(DIALOG_BOT_USE_WINHTTP)
        return winhttp(host_, https_ ? 443 : 80, https_, method, path, payload);
#else
        httplib::Headers headers = {{"Authorization", "Bearer " + token_},
                                    {"Accept", "application/json"}};
        httplib::Result res;
        auto& client = httpClient();
        if (method == "GET") {
            res = client.Get(path.c_str(), headers);
        } else {
            headers.emplace("Content-Type", "application/json");
            if (method == "POST") res = client.Post(path.c_str(), headers, payload, "application/json");
            else if (method == "PATCH") res = client.Patch(path.c_str(), headers, payload, "application/json");
            else if (method == "DELETE") res = client.Delete(path.c_str(), headers);
            else return R"({"error":"Unsupported method"})";
        }
        if (!res) return R"({"error":"Could not reach Dialog backend"})";
        return res->body;
#endif
    }

    std::string localRequest(const std::string& method, const std::string& path,
                             const std::string& payload) {
#if defined(DIALOG_BOT_USE_STATIC)
        char* out = dialog_bot_local_request("127.0.0.1", 17890, method.c_str(),
                                             path.c_str(), payload.c_str());
        std::string result = out ? out : R"({"error":"Empty response"})";
        dialog_bot_free(out);
        return result;
#elif defined(DIALOG_BOT_USE_WINHTTP)
        return winhttp("127.0.0.1", 17890, false, method, path, payload);
#else
        httplib::Client client("127.0.0.1", 17890);
        httplib::Result res = method == "GET"
            ? client.Get(path.c_str(), {{"Accept", "application/json"}})
            : client.Post(path.c_str(), {{"Content-Type", "application/json"}},
                          payload, "application/json");
        if (!res) return R"({"error":"Local bridge unavailable"})";
        return res->body;
#endif
    }

    std::string postLocal(const std::string& path, const std::string& payload) {
        return localRequest("POST", path, payload);
    }

    static std::string encode(const std::string& value) {
        static const char* hex = "0123456789ABCDEF";
        std::string out;
        for (unsigned char c : value) {
            if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += static_cast<char>(c);
            else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
        }
        return out;
    }

#if defined(DIALOG_BOT_USE_HTTPLIB)
    httplib::Client& httpClient() {
        if (!client_) {
            client_.reset(new httplib::Client(host_, https_ ? 443 : 80));
            client_->set_connection_timeout(5);
            client_->set_read_timeout(30);
            client_->set_follow_location(true);
        }
        return *client_;
    }
    std::unique_ptr<httplib::Client> client_;
#endif

#if defined(DIALOG_BOT_USE_WINHTTP)
    std::string winhttp(const std::string& host, int port, bool https,
                        const std::string& method, const std::string& path,
                        const std::string& payload) {
        auto wide = [](const std::string& s) { return std::wstring(s.begin(), s.end()); };
        HINTERNET session = WinHttpOpen(L"DialogBot/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) return R"({"error":"WinHttpOpen failed"})";
        HINTERNET connection = WinHttpConnect(session, wide(host).c_str(),
            static_cast<INTERNET_PORT>(port), 0);
        if (!connection) { WinHttpCloseHandle(session); return R"({"error":"WinHttpConnect failed"})"; }
        HINTERNET request = WinHttpOpenRequest(connection, wide(method).c_str(), wide(path).c_str(),
            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
            https ? WINHTTP_FLAG_SECURE : 0);
        if (!request) { WinHttpCloseHandle(connection); WinHttpCloseHandle(session); return R"({"error":"WinHttpOpenRequest failed"})"; }
        std::wstring headers = L"Authorization: Bearer " + wide(token_) + L"\r\nAccept: application/json\r\n";
        if (method != "GET") headers += L"Content-Type: application/json\r\n";
        WinHttpAddRequestHeaders(request, headers.c_str(), (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD);
        LPVOID bodyData = payload.empty() ? nullptr : const_cast<char*>(payload.data());
        DWORD bodySize = static_cast<DWORD>(payload.size());
        if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                bodyData, bodySize, bodySize, 0)) {
            WinHttpCloseHandle(request); WinHttpCloseHandle(connection); WinHttpCloseHandle(session);
            return R"({"error":"WinHttpSendRequest failed"})";
        }
        if (!WinHttpReceiveResponse(request, nullptr)) {
            WinHttpCloseHandle(request); WinHttpCloseHandle(connection); WinHttpCloseHandle(session);
            return R"({"error":"WinHttpReceiveResponse failed"})";
        }
        std::string out;
        DWORD available = 0;
        while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
            std::string chunk(available, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(request, &chunk[0], available, &read)) break;
            out.append(chunk.data(), read);
            if (read < available) break;
        }
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return out.empty() ? R"({"error":"Empty response"})" : out;
    }
#endif

    std::string host_;
    std::string token_;
    std::string authKey_;
    std::string appId_;
    std::string version_ = "v1";
    bool https_;
    bool running_ = false;
    std::map<std::string, CommandCallback> commandCallbacks_;
    std::map<std::string, ButtonCallback> buttonCallbacks_;
    std::map<std::string, std::string> commandDescriptions_;
    std::map<std::string, std::map<std::string, std::function<void(const json&)>>> callbacks_;
};

} // namespace dialog
