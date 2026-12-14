#include <gtest/gtest.h>

#include "rdm/browser/ipc_transport.hpp"
#include "rdm/browser/manifest_installer.hpp"
#include "rdm/browser/native_messaging.hpp"
#include "rdm/core/json.hpp"
#include "rdm/core/uuid.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

using rdm::browser::BrowserType;
using rdm::browser::InspectNativeHostManifest;
using rdm::browser::InstallNativeHostManifest;
using rdm::browser::IpcClient;
using rdm::browser::IpcRequest;
using rdm::browser::IpcResponse;
using rdm::browser::IpcServer;
using rdm::browser::kMaxNativeMessageBytes;
using rdm::browser::kNativeHostName;
using rdm::browser::ReadNativeMessage;
using rdm::browser::RemoveNativeHostManifest;
using rdm::browser::WriteNativeMessage;
using rdm::core::JsonObject;
using rdm::core::JsonValue;

class BrowserIpcTest : public ::testing::Test {
protected:
    void SetUp() override {
        temp_dir_ = std::filesystem::temp_directory_path() /
                    ("rdm_browser_test_" + rdm::core::GenerateUuidV4().substr(0, 8));
        std::filesystem::create_directories(temp_dir_);
    }

    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(temp_dir_, ec);
    }

    std::filesystem::path temp_dir_;
};

TEST_F(BrowserIpcTest, NativeMessagingFramingRoundTripAndValidation) {
    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);

    JsonObject payload;
    payload["type"] = JsonValue("add_download");
    payload["url"] = JsonValue("https://example.com/archive.tar.xz");
    ASSERT_TRUE(WriteNativeMessage(stream, JsonValue(payload)).HasValue());

    stream.seekg(0);
    auto first = ReadNativeMessage(stream);
    ASSERT_TRUE(first.HasValue()) << first.GetError().message;
    ASSERT_TRUE(first.Value().has_value());
    EXPECT_EQ(first.Value()->Find("url")->AsString(), "https://example.com/archive.tar.xz");

    auto eof_msg = ReadNativeMessage(stream);
    ASSERT_TRUE(eof_msg.HasValue());
    EXPECT_FALSE(eof_msg.Value().has_value());

    std::stringstream bad_stream(std::ios::in | std::ios::out | std::ios::binary);
    const std::uint32_t bad_len = static_cast<std::uint32_t>(kMaxNativeMessageBytes + 64);
    std::array<char, 4> hdr{};
    std::memcpy(hdr.data(), &bad_len, sizeof(bad_len));
    bad_stream.write(hdr.data(), 4);
    bad_stream.seekg(0);
    auto bad_res = ReadNativeMessage(bad_stream);
    EXPECT_FALSE(bad_res.HasValue());
}

TEST_F(BrowserIpcTest, LocalIpcServerAndClientRoundTrip) {
#if defined(_WIN32)
    const std::string endpoint = "\\\\.\\pipe\\RDM_TEST_" + rdm::core::GenerateUuidV4().substr(0, 8);
#else
    const std::string endpoint = (temp_dir_ / "test.sock").string();
#endif

    IpcServer server;
    auto start_res = server.Start(endpoint, [](const IpcRequest& req) {
        IpcResponse resp;
        resp.ok = true;
        if (req.command == "ping") {
            resp.data["app"] = JsonValue("RDM");
        } else if (req.command == "add_download") {
            const auto it = req.payload.find("url");
            resp.data["received_url"] = (it != req.payload.end()) ? it->second : JsonValue("");
            resp.data["id"] = JsonValue("dl-123");
        } else {
            resp.ok = false;
            resp.error = "unknown";
        }
        return resp;
    });
    ASSERT_TRUE(start_res.HasValue()) << start_res.GetError().message;
    ASSERT_TRUE(server.IsRunning());

    IpcRequest ping;
    ping.command = "ping";
    auto ping_resp = IpcClient::SendRequest(ping, endpoint);
    ASSERT_TRUE(ping_resp.HasValue()) << ping_resp.GetError().message;
    EXPECT_TRUE(ping_resp.Value().ok);
    EXPECT_EQ(ping_resp.Value().data.at("app").AsString(), "RDM");

    IpcRequest add;
    add.command = "add_download";
    add.payload["url"] = JsonValue("https://downloads.example.org/app.deb");
    auto add_resp = IpcClient::SendRequest(add, endpoint);
    ASSERT_TRUE(add_resp.HasValue()) << add_resp.GetError().message;
    EXPECT_TRUE(add_resp.Value().ok);
    EXPECT_EQ(add_resp.Value().data.at("received_url").AsString(),
              "https://downloads.example.org/app.deb");

    server.Stop();
    EXPECT_FALSE(server.IsRunning());

    auto after_stop = IpcClient::SendRequest(ping, endpoint, 200);
    EXPECT_FALSE(after_stop.HasValue());
}

TEST_F(BrowserIpcTest, NativeManifestInstallerGeneratesValidChromeAndFirefoxManifests) {
    const auto host_bin = temp_dir_ / "rdm-native-host";
    const auto manifest_root = temp_dir_ / "manifests";

    auto chrome_res = InstallNativeHostManifest(
        BrowserType::Chrome, host_bin, {"abcdefghijklmnopabcdefghijklmnop"}, manifest_root);
    ASSERT_TRUE(chrome_res.HasValue()) << chrome_res.GetError().message;
    EXPECT_TRUE(chrome_res.Value().installed);
    EXPECT_TRUE(InspectNativeHostManifest(BrowserType::Chrome, manifest_root).installed);

    {
        std::ifstream chrome_in(chrome_res.Value().manifest_path);
        std::string chrome_raw((std::istreambuf_iterator<char>(chrome_in)),
                               std::istreambuf_iterator<char>());
        auto chrome_json = JsonValue::Parse(chrome_raw);
        ASSERT_TRUE(chrome_json.HasValue());
        EXPECT_EQ(chrome_json.Value().Find("name")->AsString(), kNativeHostName);
        EXPECT_EQ(chrome_json.Value().Find("type")->AsString(), "stdio");
        EXPECT_EQ(chrome_json.Value().Find("path")->AsString(), host_bin.string());
        ASSERT_TRUE(chrome_json.Value().Find("allowed_origins")->IsArray());
        EXPECT_EQ(chrome_json.Value().Find("allowed_origins")->AsArray()[0].AsString(),
                  "chrome-extension://abcdefghijklmnopabcdefghijklmnop/");
    }

    auto firefox_res = InstallNativeHostManifest(BrowserType::Firefox, host_bin, {}, manifest_root);
    ASSERT_TRUE(firefox_res.HasValue()) << firefox_res.GetError().message;
    {
        std::ifstream ff_in(firefox_res.Value().manifest_path);
        std::string ff_raw((std::istreambuf_iterator<char>(ff_in)),
                           std::istreambuf_iterator<char>());
        auto ff_json = JsonValue::Parse(ff_raw);
        ASSERT_TRUE(ff_json.HasValue());
        ASSERT_TRUE(ff_json.Value().Find("allowed_extensions")->IsArray());
        EXPECT_EQ(ff_json.Value().Find("allowed_extensions")->AsArray()[0].AsString(),
                  "rdm@rdm-project.org");
    }

    ASSERT_TRUE(RemoveNativeHostManifest(BrowserType::Chrome, manifest_root).HasValue());
    EXPECT_FALSE(InspectNativeHostManifest(BrowserType::Chrome, manifest_root).installed);
}

}  // namespace
