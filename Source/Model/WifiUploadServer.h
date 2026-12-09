#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <memory>

namespace tracknotes
{

class WifiUploadServer final : private juce::Thread
{
public:
    static constexpr int kInactivityTimeoutMinutes = 15;
    static constexpr size_t kMaxUploadBytes = 25u * 1024u * 1024u; // 25 MB safety limit

    struct UploadEvent
    {
        enum class Kind { Photo, AudioMemo, QuickNote };
        Kind kind = Kind::Photo;
        int targetInstanceNumber = 0;
        juce::String trackHeading;
        juce::String summary;
    };

    WifiUploadServer();
    ~WifiUploadServer() override;

    bool startServer (int defaultInstanceNumber);
    void stopServer();
    bool isRunning() const noexcept { return running.load (std::memory_order_acquire); }

    juce::String getSessionUrl() const;
    juce::String getLocalIpAddress() const;
    int getPort() const noexcept { return boundPort.load (std::memory_order_relaxed); }
    juce::String getToken() const;

    int getRemainingTimeoutSeconds() const noexcept;
    int getReceivedPhotoCount() const noexcept { return receivedPhotos.load (std::memory_order_relaxed); }
    int getReceivedAudioCount() const noexcept { return receivedAudios.load (std::memory_order_relaxed); }
    int getReceivedNoteCount() const noexcept  { return receivedNotes.load (std::memory_order_relaxed); }

    std::function<void (const UploadEvent&)> onUploadEvent;
    std::function<void ()> onServerStopped;

    static juce::String detectBestLocalLanIp();

private:
    void run() override;
    void handleClientConnection (std::unique_ptr<juce::StreamingSocket> client);
    void touchActivity() noexcept;

    static juce::String generateRandomToken (int length = 12);
    static juce::String urlDecode (const juce::String& encoded);
    static juce::String jsonEscape (const juce::String& raw);
    static juce::StringPairArray parseQueryString (const juce::String& query);
    static void sendHttpResponse (juce::StreamingSocket& client,
                                  int statusCode,
                                  const char* statusText,
                                  const char* contentType,
                                  const void* body,
                                  size_t bodySize);
    static void sendJsonResponse (juce::StreamingSocket& client,
                                  int statusCode,
                                  const char* statusText,
                                  const juce::String& json);

    juce::String buildMobileHtmlPage() const;
    juce::String buildTracksJson() const;

    mutable juce::CriticalSection infoLock;
    std::unique_ptr<juce::StreamingSocket> listenerSocket;
    juce::String localIp { "127.0.0.1" };
    juce::String sessionToken;
    int defaultInstNum = 0;

    std::atomic<int> boundPort { 0 };
    std::atomic<bool> running { false };
    std::atomic<juce::int64> lastActivityEpochMs { 0 };
    std::atomic<int> receivedPhotos { 0 };
    std::atomic<int> receivedAudios { 0 };
    std::atomic<int> receivedNotes { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WifiUploadServer)
};

} // namespace tracknotes
