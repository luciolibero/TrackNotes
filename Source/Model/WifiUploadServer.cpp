#include "WifiUploadServer.h"
#include "InstanceRegistry.h"
#include "Localization.h"
#include "../PluginProcessor.h"

#include <algorithm>
#include <cstring>

namespace tracknotes
{

WifiUploadServer::WifiUploadServer()
    : juce::Thread ("TrackNotesWifiUploadServer")
{
}

WifiUploadServer::~WifiUploadServer()
{
    stopServer();
}

juce::String WifiUploadServer::detectBestLocalLanIp()
{
    const auto addresses = juce::IPAddress::getAllAddresses (false);
    juce::String fallback;

    for (const auto& ip : addresses)
    {
        if (ip.isNull() || ip == juce::IPAddress::local())
            continue;

        const auto str = ip.toString();
        if (str.startsWith ("127."))
            continue;
        if (str.startsWith ("192.168."))
            return str;
        if (str.startsWith ("10.") && fallback.isEmpty())
            fallback = str;
        if (str.startsWith ("172.") && fallback.isEmpty())
            fallback = str;
        if (fallback.isEmpty() && ! str.startsWith ("169.254."))
            fallback = str;
    }

    return fallback.isNotEmpty() ? fallback : "127.0.0.1";
}

juce::String WifiUploadServer::generateRandomToken (int length)
{
    static constexpr char kChars[] = "abcdefghijkmnpqrstuvwxyz23456789";
    static constexpr int kNumChars = static_cast<int> (sizeof (kChars) - 1);

    juce::Random rng (juce::Time::currentTimeMillis() ^ static_cast<juce::int64> (juce::Time::getHighResolutionTicks()));
    juce::String tok;
    tok.preallocateBytes (static_cast<size_t> (length));
    for (int i = 0; i < length; ++i)
        tok += juce::juce_wchar (kChars[rng.nextInt (kNumChars)]);
    return tok;
}

bool WifiUploadServer::startServer (int defaultInstanceNumber)
{
    stopServer();

    auto sock = std::make_unique<juce::StreamingSocket>();
    int chosenPort = 0;
    for (int port = 49152; port <= 49250; ++port)
    {
        if (sock->createListener (port, {}))
        {
            chosenPort = port;
            break;
        }
    }

    if (chosenPort == 0)
        return false;

    {
        const juce::ScopedLock sl (infoLock);
        listenerSocket = std::move (sock);
        localIp = detectBestLocalLanIp();
        sessionToken = generateRandomToken (12);
        defaultInstNum = defaultInstanceNumber;
    }

    boundPort.store (chosenPort, std::memory_order_relaxed);
    receivedPhotos.store (0, std::memory_order_relaxed);
    receivedAudios.store (0, std::memory_order_relaxed);
    receivedNotes.store (0, std::memory_order_relaxed);
    touchActivity();
    running.store (true, std::memory_order_release);

    startThread (juce::Thread::Priority::normal);
    return true;
}

void WifiUploadServer::stopServer()
{
    const bool wasRunning = running.exchange (false, std::memory_order_acq_rel);
    signalThreadShouldExit();

    {
        const juce::ScopedLock sl (infoLock);
        if (listenerSocket != nullptr)
            listenerSocket->close();
    }

    if (isThreadRunning())
        stopThread (2500);

    {
        const juce::ScopedLock sl (infoLock);
        listenerSocket.reset();
    }
    boundPort.store (0, std::memory_order_relaxed);

    if (wasRunning && onServerStopped)
    {
        auto cb = onServerStopped;
        if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
            juce::MessageManager::callAsync (std::move (cb));
    }
}

juce::String WifiUploadServer::getLocalIpAddress() const
{
    const juce::ScopedLock sl (infoLock);
    return localIp;
}

juce::String WifiUploadServer::getToken() const
{
    const juce::ScopedLock sl (infoLock);
    return sessionToken;
}

juce::String WifiUploadServer::getSessionUrl() const
{
    const int p = getPort();
    if (p <= 0)
        return {};

    const juce::ScopedLock sl (infoLock);
    return "http://" + localIp + ":" + juce::String (p) + "/?t=" + sessionToken;
}

void WifiUploadServer::touchActivity() noexcept
{
    lastActivityEpochMs.store (juce::Time::currentTimeMillis(), std::memory_order_relaxed);
}

int WifiUploadServer::getRemainingTimeoutSeconds() const noexcept
{
    if (! isRunning())
        return 0;

    const juce::int64 elapsedMs = juce::Time::currentTimeMillis() - lastActivityEpochMs.load (std::memory_order_relaxed);
    const juce::int64 limitMs = static_cast<juce::int64> (kInactivityTimeoutMinutes) * 60 * 1000;
    return static_cast<int> (std::max<juce::int64> (0, (limitMs - elapsedMs) / 1000));
}

void WifiUploadServer::run()
{
    while (! threadShouldExit() && running.load (std::memory_order_acquire))
    {
        if (getRemainingTimeoutSeconds() <= 0)
            break;

        juce::StreamingSocket* sockPtr = nullptr;
        {
            const juce::ScopedLock sl (infoLock);
            sockPtr = listenerSocket.get();
        }
        if (sockPtr == nullptr)
            break;

        const int ready = sockPtr->waitUntilReady (true, 250);
        if (ready <= 0)
            continue;

        std::unique_ptr<juce::StreamingSocket> client (sockPtr->waitForNextConnection());
        if (client != nullptr)
            handleClientConnection (std::move (client));
    }

    const bool stillMarkedRunning = running.exchange (false, std::memory_order_acq_rel);
    if (stillMarkedRunning && onServerStopped)
    {
        auto cb = onServerStopped;
        if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
            juce::MessageManager::callAsync (std::move (cb));
    }
}

juce::String WifiUploadServer::urlDecode (const juce::String& encoded)
{
    return juce::URL::removeEscapeChars (encoded.replace ("+", " "));
}

juce::String WifiUploadServer::jsonEscape (const juce::String& raw)
{
    juce::String out;
    out.preallocateBytes (raw.getNumBytesAsUTF8() + 8);
    for (auto ptr = raw.getCharPointer(); ! ptr.isEmpty(); ++ptr)
    {
        const auto c = *ptr;
        if (c == '\\')      out << "\\\\";
        else if (c == '"')  out << "\\\"";
        else if (c == '\n') out << "\\n";
        else if (c == '\r') out << "\\r";
        else if (c == '\t') out << "\\t";
        else if (c >= 32)   out << c;
    }
    return out;
}

juce::StringPairArray WifiUploadServer::parseQueryString (const juce::String& query)
{
    juce::StringPairArray params;
    auto tokens = juce::StringArray::fromTokens (query, "&", {});
    for (const auto& kv : tokens)
    {
        const int eq = kv.indexOfChar ('=');
        if (eq > 0)
            params.set (urlDecode (kv.substring (0, eq)), urlDecode (kv.substring (eq + 1)));
    }
    return params;
}

void WifiUploadServer::sendHttpResponse (juce::StreamingSocket& client,
                                         int statusCode,
                                         const char* statusText,
                                         const char* contentType,
                                         const void* body,
                                         size_t bodySize)
{
    juce::String header;
    header << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
           << "Content-Type: " << contentType << "\r\n"
           << "Content-Length: " << static_cast<juce::int64> (bodySize) << "\r\n"
           << "Cache-Control: no-store\r\n"
           << "Connection: close\r\n\r\n";

    const auto headerUtf8 = header.toUTF8();
    const int headerLen = static_cast<int> (std::strlen (headerUtf8.getAddress()));
    client.write (headerUtf8.getAddress(), headerLen);

    if (body != nullptr && bodySize > 0)
    {
        const auto* bytes = static_cast<const char*> (body);
        size_t sent = 0;
        while (sent < bodySize)
        {
            const int chunk = static_cast<int> (std::min<size_t> (32768, bodySize - sent));
            const int written = client.write (bytes + sent, chunk);
            if (written <= 0)
                break;
            sent += static_cast<size_t> (written);
        }
    }
}

void WifiUploadServer::sendJsonResponse (juce::StreamingSocket& client,
                                         int statusCode,
                                         const char* statusText,
                                         const juce::String& json)
{
    const auto utf8 = json.toUTF8();
    sendHttpResponse (client, statusCode, statusText, "application/json; charset=utf-8",
                      utf8.getAddress(), std::strlen (utf8.getAddress()));
}

void WifiUploadServer::handleClientConnection (std::unique_ptr<juce::StreamingSocket> client)
{
    if (client == nullptr || ! client->isConnected())
        return;

    // 1) Read HTTP headers up to \r\n\r\n
    std::string rawHeaders;
    rawHeaders.reserve (2048);
    std::vector<char> bodyRemainder;

    char tempBuf[4096];
    size_t headerEndPos = std::string::npos;

    while (rawHeaders.size() < 16384 && ! threadShouldExit())
    {
        if (client->waitUntilReady (true, 4000) <= 0)
            break;

        const int n = client->read (tempBuf, sizeof (tempBuf), false);
        if (n <= 0)
            break;

        rawHeaders.append (tempBuf, static_cast<size_t> (n));
        headerEndPos = rawHeaders.find ("\r\n\r\n");
        if (headerEndPos != std::string::npos)
        {
            const size_t bodyStart = headerEndPos + 4;
            if (bodyStart < rawHeaders.size())
                bodyRemainder.assign (rawHeaders.begin() + static_cast<std::ptrdiff_t> (bodyStart), rawHeaders.end());
            rawHeaders.resize (headerEndPos);
            break;
        }
    }

    if (headerEndPos == std::string::npos)
        return;

    const auto headerLines = juce::StringArray::fromLines (juce::String::fromUTF8 (rawHeaders.data(),
                                                                                   static_cast<int> (rawHeaders.size())));
    if (headerLines.isEmpty())
        return;

    const auto requestLine = juce::StringArray::fromTokens (headerLines[0], " ", {});
    if (requestLine.size() < 2)
        return;

    const auto method = requestLine[0].toUpperCase();
    const auto fullTarget = requestLine[1];
    const int qIdx = fullTarget.indexOfChar ('?');
    const auto path = (qIdx >= 0) ? fullTarget.substring (0, qIdx) : fullTarget;
    const auto query = (qIdx >= 0) ? fullTarget.substring (qIdx + 1) : juce::String();
    const auto params = parseQueryString (query);

    size_t contentLength = 0;
    juce::String headerToken;
    for (int i = 1; i < headerLines.size(); ++i)
    {
        const int colon = headerLines[i].indexOfChar (':');
        if (colon <= 0)
            continue;
        const auto key = headerLines[i].substring (0, colon).trim().toLowerCase();
        const auto val = headerLines[i].substring (colon + 1).trim();
        if (key == "content-length")
            contentLength = static_cast<size_t> (std::max<juce::int64> (0, val.getLargeIntValue()));
        else if (key == "x-tn-token")
            headerToken = val;
    }

    const auto expectedToken = getToken();
    const auto providedToken = params["t"].isNotEmpty() ? params["t"] : headerToken;
    if (expectedToken.isEmpty() || providedToken != expectedToken)
    {
        sendJsonResponse (*client, 403, "Forbidden", "{\"ok\":false,\"error\":\"Invalid or expired session token\"}");
        return;
    }

    touchActivity();

    // Handle GET endpoints
    if (method == "GET")
    {
        if (path == "/" || path == "/index.html")
        {
            const auto html = buildMobileHtmlPage();
            const auto utf8 = html.toUTF8();
            sendHttpResponse (*client, 200, "OK", "text/html; charset=utf-8",
                              utf8.getAddress(), std::strlen (utf8.getAddress()));
            return;
        }
        if (path == "/api/tracks")
        {
            sendJsonResponse (*client, 200, "OK", buildTracksJson());
            return;
        }

        sendJsonResponse (*client, 404, "Not Found", "{\"ok\":false,\"error\":\"Not found\"}");
        return;
    }

    // Handle POST endpoints
    if (method == "POST")
    {
        if (contentLength == 0 || contentLength > kMaxUploadBytes)
        {
            sendJsonResponse (*client, 413, "Payload Too Large",
                              "{\"ok\":false,\"error\":\"File empty or exceeds 25 MB limit\"}");
            return;
        }

        juce::MemoryBlock body;
        body.setSize (contentLength, false);
        size_t received = std::min (contentLength, bodyRemainder.size());
        if (received > 0)
            std::memcpy (body.getData(), bodyRemainder.data(), received);

        while (received < contentLength && ! threadShouldExit())
        {
            if (client->waitUntilReady (true, 8000) <= 0)
                break;
            const int toRead = static_cast<int> (std::min<size_t> (65536, contentLength - received));
            const int n = client->read (static_cast<char*> (body.getData()) + received, toRead, false);
            if (n <= 0)
                break;
            received += static_cast<size_t> (n);
        }

        if (received < contentLength)
        {
            sendJsonResponse (*client, 400, "Bad Request", "{\"ok\":false,\"error\":\"Incomplete upload\"}");
            return;
        }

        int targetInst = params["inst"].getIntValue();
        if (targetInst <= 0)
        {
            const juce::ScopedLock sl (infoLock);
            targetInst = defaultInstNum;
        }

        auto emitEvent = [this] (UploadEvent ev)
        {
            if (onUploadEvent)
            {
                auto cb = onUploadEvent;
                if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
                    juce::MessageManager::callAsync ([cb = std::move (cb), ev = std::move (ev)] { cb (ev); });
                else
                    cb (ev);
            }
        };

        if (path == "/api/upload-photo")
        {
            const auto caption = params["caption"].trim();
            bool ok = false;
            juce::String err;
            juce::String heading;

            InstanceRegistry::getInstance().withProcessorByNumber (targetInst,
                [&] (TrackNotesAudioProcessor& proc)
                {
                    auto res = proc.addImageFromMemory (body.getData(), body.getSize(), caption, nullptr, true);
                    ok = res.success;
                    err = res.errorMessage;
                    heading = proc.captureTrackSnapshot().getDisplayHeading();
                });

            if (ok)
            {
                receivedPhotos.fetch_add (1, std::memory_order_relaxed);
                emitEvent ({ UploadEvent::Kind::Photo, targetInst, heading,
                             caption.isNotEmpty() ? caption : tr ("Foto ricevuta", "Photo received") });
                sendJsonResponse (*client, 200, "OK",
                                  "{\"ok\":true,\"track\":\"" + jsonEscape (heading) + "\"}");
            }
            else
            {
                sendJsonResponse (*client, 400, "Bad Request",
                                  "{\"ok\":false,\"error\":\"" + jsonEscape (err.isNotEmpty() ? err : "Upload failed") + "\"}");
            }
            return;
        }

        if (path == "/api/upload-audio")
        {
            const auto label = params["label"].trim();
            const auto ext = params["ext"].trim();
            bool ok = false;
            juce::String err;
            juce::String heading;

            InstanceRegistry::getInstance().withProcessorByNumber (targetInst,
                [&] (TrackNotesAudioProcessor& proc)
                {
                    ok = proc.addAudioMemoFromMemory (body.getData(), body.getSize(), ext, label, &err, true);
                    heading = proc.captureTrackSnapshot().getDisplayHeading();
                });

            if (ok)
            {
                receivedAudios.fetch_add (1, std::memory_order_relaxed);
                emitEvent ({ UploadEvent::Kind::AudioMemo, targetInst, heading,
                             label.isNotEmpty() ? label : tr ("Nota vocale ricevuta", "Voice memo received") });
                sendJsonResponse (*client, 200, "OK",
                                  "{\"ok\":true,\"track\":\"" + jsonEscape (heading) + "\"}");
            }
            else
            {
                sendJsonResponse (*client, 400, "Bad Request",
                                  "{\"ok\":false,\"error\":\"" + jsonEscape (err.isNotEmpty() ? err : "Audio import failed") + "\"}");
            }
            return;
        }

        if (path == "/api/append-note")
        {
            const auto noteText = juce::String::fromUTF8 (static_cast<const char*> (body.getData()),
                                                          static_cast<int> (body.getSize())).trim();
            if (noteText.isEmpty())
            {
                sendJsonResponse (*client, 400, "Bad Request", "{\"ok\":false,\"error\":\"Empty note\"}");
                return;
            }

            bool found = false;
            juce::String heading;
            InstanceRegistry::getInstance().withProcessorByNumber (targetInst,
                [&] (TrackNotesAudioProcessor& proc)
                {
                    proc.appendQuickNote (noteText, true);
                    heading = proc.captureTrackSnapshot().getDisplayHeading();
                    found = true;
                });

            if (found)
            {
                receivedNotes.fetch_add (1, std::memory_order_relaxed);
                emitEvent ({ UploadEvent::Kind::QuickNote, targetInst, heading, noteText.substring (0, 60) });
                sendJsonResponse (*client, 200, "OK",
                                  "{\"ok\":true,\"track\":\"" + jsonEscape (heading) + "\"}");
            }
            else
            {
                sendJsonResponse (*client, 404, "Not Found", "{\"ok\":false,\"error\":\"Track not found\"}");
            }
            return;
        }
    }

    sendJsonResponse (*client, 405, "Method Not Allowed", "{\"ok\":false,\"error\":\"Unsupported method\"}");
}

juce::String WifiUploadServer::buildTracksJson() const
{
    const auto snaps = InstanceRegistry::getInstance().captureAllSnapshots();
    int defInst = 0;
    {
        const juce::ScopedLock sl (infoLock);
        defInst = defaultInstNum;
    }

    juce::String json = "{\"ok\":true,\"defaultId\":" + juce::String (defInst) + ",\"tracks\":[";
    for (size_t i = 0; i < snaps.size(); ++i)
    {
        if (i > 0)
            json << ",";
        const auto& s = snaps[i];
        json << "{\"id\":" << s.instanceNumber
             << ",\"name\":\"" << jsonEscape (s.getDisplayHeading()) << "\""
             << ",\"photos\":" << static_cast<int> (s.document.images.size())
             << ",\"memos\":" << static_cast<int> (s.document.audioMemos.size())
             << "}";
    }
    json << "]}";
    return json;
}

juce::String WifiUploadServer::buildMobileHtmlPage() const
{
    const bool en = Localization::getInstance().isEnglish();
    const auto tok = getToken();

    juce::String html;
    html << "<!doctype html><html lang=\"" << (en ? "en" : "it") << "\"><head>"
         << "<meta charset=\"utf-8\">"
         << "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1,maximum-scale=1\">"
         << "<title>TrackNotes by CQLab — Live Room</title>"
         << "<style>"
         << "*{box-sizing:border-box;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif}"
         << "body{margin:0;background:#11141a;color:#edf1f7;padding:16px;max-width:520px;margin:0 auto}"
         << ".hdr{display:flex;align-items:center;gap:12px;margin-bottom:16px}"
         << ".badge{background:#4f8cff;color:#fff;font-weight:800;width:40px;height:36px;border-radius:9px;display:flex;align-items:center;justify-content:center;font-size:16px}"
         << "h1{margin:0;font-size:19px} .sub{color:#9aa6ba;font-size:12px;margin-top:2px}"
         << ".card{background:#1a1e27;border:1px solid #2c3344;border-radius:12px;padding:14px;margin-bottom:14px}"
         << "label{display:block;font-size:12px;font-weight:700;color:#9aa6ba;margin-bottom:6px;text-transform:uppercase;letter-spacing:.4px}"
         << "select,input[type=text],textarea{width:100%;background:#101319;color:#edf1f7;border:1px solid #353e52;border-radius:8px;padding:10px 12px;font-size:15px}"
         << "textarea{min-height:84px;resize:vertical}"
         << ".btn{width:100%;border:0;border-radius:10px;padding:13px 16px;font-size:15px;font-weight:700;cursor:pointer;margin-top:10px}"
         << ".btn-pri{background:#4f8cff;color:#fff} .btn-ok{background:#38c97e;color:#08160f} .btn-sec{background:#262d3d;color:#edf1f7}"
         << ".btn:disabled{opacity:.45}"
         << ".status{padding:10px 12px;border-radius:8px;font-size:13px;font-weight:600;margin-top:10px;display:none}"
         << ".ok{background:#153626;color:#4ce395;border:1px solid #2a6e4b;display:block}"
         << ".err{background:#3a181c;color:#ff7b86;border:1px solid #7d2c35;display:block}"
         << ".row{display:flex;gap:8px;align-items:center} .row select{flex:1}"
         << ".ref{width:auto;margin:0;padding:10px 12px}"
         << "</style></head><body>"
         << "<div class=\"hdr\"><div class=\"badge\">TN</div><div>"
         << "<h1>TrackNotes by CQLab</h1>"
         << "<div class=\"sub\">Live Room · " << (en ? "Local Wi-Fi · Zero Cloud" : "Wi-Fi Locale · Zero Cloud") << "</div>"
         << "</div></div>"
         << "<div class=\"card\">"
         << "<label>" << (en ? "Target DAW Track" : "Traccia DAW di destinazione") << "</label>"
         << "<div class=\"row\"><select id=\"trackSel\"></select>"
         << "<button class=\"btn btn-sec ref\" onclick=\"loadTracks()\">&#8635;</button></div>"
         << "</div>"
         << "<div class=\"card\">"
         << "<label>" << (en ? "1. Send Miking / Amp Photos" : "1. Invia Foto Microfonazioni / Ampli") << "</label>"
         << "<input id=\"photoCap\" type=\"text\" placeholder=\"" << (en ? "Optional caption (e.g. SM57 Snare Top)" : "Didascalia opzionale (es. SM57 Rullante Top)") << "\">"
         << "<input id=\"photoFile\" type=\"file\" accept=\"image/*\" multiple style=\"display:none\" onchange=\"uploadPhotos(this.files)\">"
         << "<button class=\"btn btn-pri\" onclick=\"document.getElementById('photoFile').click()\">"
         << (en ? "Take Photo / Choose from Gallery" : "Scatta Foto / Scegli da Galleria") << "</button>"
         << "</div>"
         << "<div class=\"card\">"
         << "<label>" << (en ? "2. Send Voice Memo (max 60s)" : "2. Invia Nota Vocale (max 60s)") << "</label>"
         << "<input id=\"audioLbl\" type=\"text\" placeholder=\"" << (en ? "Optional label (e.g. Live room mic notes)" : "Titolo opzionale (es. Note microfonazione sala)") << "\">"
         << "<input id=\"audioFile\" type=\"file\" accept=\"audio/*\" capture style=\"display:none\" onchange=\"uploadAudio(this.files[0])\">"
         << "<button class=\"btn btn-ok\" onclick=\"document.getElementById('audioFile').click()\">"
         << (en ? "Record / Choose Voice Memo" : "Registra / Scegli Nota Vocale") << "</button>"
         << "</div>"
         << "<div class=\"card\">"
         << "<label>" << (en ? "3. Quick Studio Note" : "3. Nota Testuale Rapida") << "</label>"
         << "<textarea id=\"noteTxt\" placeholder=\"" << (en ? "Type a quick recall note from the live room..." : "Scrivi una nota veloce dalla sala ripresa...") << "\"></textarea>"
         << "<button class=\"btn btn-sec\" onclick=\"sendNote()\">" << (en ? "Append Note to Track" : "Aggiungi Nota alla Traccia") << "</button>"
         << "</div>"
         << "<div id=\"msg\" class=\"status\"></div>"
         << "<script>"
         << "const TOK='" << tok << "';"
         << "function showMsg(t,ok){const m=document.getElementById('msg');m.className='status '+(ok?'ok':'err');m.textContent=t;}"
         << "async function loadTracks(){"
         << "  try{const r=await fetch('/api/tracks?t='+TOK);const j=await r.json();"
         << "  const sel=document.getElementById('trackSel');const prev=sel.value;sel.innerHTML='';"
         << "  j.tracks.forEach(tr=>{const o=document.createElement('option');o.value=tr.id;"
         << "  o.textContent=tr.name+' ('+tr.photos+' foto, '+tr.memos+' audio)';sel.appendChild(o);});"
         << "  if(prev && [...sel.options].some(o=>o.value===prev))sel.value=prev; else if(j.defaultId)sel.value=String(j.defaultId);"
         << "  }catch(e){showMsg('Connection error',false);}}"
         << "async function uploadPhotos(files){if(!files||!files.length)return;"
         << "  const inst=document.getElementById('trackSel').value;const cap=encodeURIComponent(document.getElementById('photoCap').value||'');"
         << "  let okCount=0;"
         << "  for(const f of files){showMsg('" << (en ? "Uploading " : "Invio ") << "'+f.name+'...',true);"
         << "    const r=await fetch('/api/upload-photo?t='+TOK+'&inst='+inst+'&caption='+cap,{method:'POST',body:f});"
         << "    const j=await r.json();if(j.ok)okCount++; else{showMsg(j.error||'Error',false);return;}}"
         << "  document.getElementById('photoCap').value='';document.getElementById('photoFile').value='';"
         << "  showMsg(okCount+' " << (en ? "photo(s) sent to DAW!" : "foto inviate alla DAW!") << "',true);loadTracks();}"
         << "async function uploadAudio(file){if(!file)return;"
         << "  const inst=document.getElementById('trackSel').value;const lbl=encodeURIComponent(document.getElementById('audioLbl').value||file.name);"
         << "  const ext=encodeURIComponent((file.name.split('.').pop()||'wav'));"
         << "  showMsg('" << (en ? "Uploading voice memo..." : "Invio nota vocale...") << "',true);"
         << "  const r=await fetch('/api/upload-audio?t='+TOK+'&inst='+inst+'&label='+lbl+'&ext='+ext,{method:'POST',body:file});"
         << "  const j=await r.json();document.getElementById('audioFile').value='';"
         << "  if(j.ok){document.getElementById('audioLbl').value='';showMsg('" << (en ? "Voice memo saved to DAW!" : "Nota vocale salvata nella DAW!") << "',true);loadTracks();}"
         << "  else showMsg(j.error||'Error',false);}"
         << "async function sendNote(){const txt=document.getElementById('noteTxt').value.trim();if(!txt)return;"
         << "  const inst=document.getElementById('trackSel').value;"
         << "  const r=await fetch('/api/append-note?t='+TOK+'&inst='+inst,{method:'POST',body:txt});"
         << "  const j=await r.json();if(j.ok){document.getElementById('noteTxt').value='';showMsg('" << (en ? "Note added to track!" : "Nota aggiunta alla traccia!") << "',true);}"
         << "  else showMsg(j.error||'Error',false);}"
         << "loadTracks();"
         << "</script></body></html>";

    return html;
}

} // namespace tracknotes
