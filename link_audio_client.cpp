// Link Audio Client - Receives audio from Link-enabled devices and plays to speakers
// Captures local audio and sends to Link session

#include <ableton/LinkAudio.hpp>
#include <portaudio.h>

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>

constexpr unsigned int SAMPLE_RATE = 44100;
constexpr unsigned int INPUT_CHANNELS = 1;   // Mono input (microphone)
constexpr unsigned int OUTPUT_CHANNELS = 2;  // Stereo output (speakers)
constexpr double QUANTUM = 4.0;

class LinkAudioClient
{
public:
    LinkAudioClient(unsigned int framesPerBuffer = 256,
                    PaDeviceIndex inputDevice = paNoDevice,
                    PaDeviceIndex outputDevice = paNoDevice)
        : linkAudio_(120.0, "LinkAudioClient")
        , running_(false)
        , inputStream_(nullptr)
        , outputStream_(nullptr)
        , framesPerBuffer_(framesPerBuffer)
        , inputDeviceIndex_(inputDevice)
        , outputDeviceIndex_(outputDevice)
        , localAudioBuffer_(framesPerBuffer * OUTPUT_CHANNELS * 8, 0.0f)
        , networkAudioBuffer_(framesPerBuffer * OUTPUT_CHANNELS * 8, 0.0f)
        , localBufferReadIndex_(0)
        , localBufferWriteIndex_(0)
        , networkBufferReadIndex_(0)
        , networkBufferWriteIndex_(0)
        , sendingAudio_(false)
        , autoSubscribeChannels_(true)
    {
        linkAudio_.enable(true);
        linkAudio_.enableStartStopSync(true);
        linkAudio_.enableLinkAudio(true);

        // Set up channels changed callback
        linkAudio_.setChannelsChangedCallback([this]() {
            onChannelsChanged();
        });

        std::cout << "LinkAudio initialized" << std::endl;
    }

    ~LinkAudioClient()
    {
        stop();
        Pa_Terminate();
    }

    void listAudioDevices()
    {
        int numDevices = Pa_GetDeviceCount();
        if (numDevices < 0)
        {
            std::cerr << "Error getting device count" << std::endl;
            return;
        }

        std::cout << "\n=== Available Audio Devices ===" << std::endl;
        std::cout << "\nInput Devices:" << std::endl;
        for (int i = 0; i < numDevices; i++)
        {
            const PaDeviceInfo* deviceInfo = Pa_GetDeviceInfo(i);
            if (deviceInfo->maxInputChannels > 0)
            {
                std::cout << "  [" << i << "] " << deviceInfo->name;
                if (i == Pa_GetDefaultInputDevice())
                {
                    std::cout << " (default)";
                }
                std::cout << std::endl;
                std::cout << "      Channels: " << deviceInfo->maxInputChannels
                          << ", Sample Rate: " << deviceInfo->defaultSampleRate << " Hz" << std::endl;
            }
        }

        std::cout << "\nOutput Devices:" << std::endl;
        for (int i = 0; i < numDevices; i++)
        {
            const PaDeviceInfo* deviceInfo = Pa_GetDeviceInfo(i);
            if (deviceInfo->maxOutputChannels > 0)
            {
                std::cout << "  [" << i << "] " << deviceInfo->name;
                if (i == Pa_GetDefaultOutputDevice())
                {
                    std::cout << " (default)";
                }
                std::cout << std::endl;
                std::cout << "      Channels: " << deviceInfo->maxOutputChannels
                          << ", Sample Rate: " << deviceInfo->defaultSampleRate << " Hz" << std::endl;
            }
        }
        std::cout << std::endl;
    }

    bool initialize()
    {
        // Initialize PortAudio
        PaError err = Pa_Initialize();
        if (err != paNoError)
        {
            std::cerr << "PortAudio error: " << Pa_GetErrorText(err) << std::endl;
            return false;
        }

        // Use specified devices or defaults
        PaDeviceIndex inputDevice = inputDeviceIndex_;
        if (inputDevice == paNoDevice)
        {
            inputDevice = Pa_GetDefaultInputDevice();
        }

        PaDeviceIndex outputDevice = outputDeviceIndex_;
        if (outputDevice == paNoDevice)
        {
            outputDevice = Pa_GetDefaultOutputDevice();
        }

        if (inputDevice == paNoDevice)
        {
            std::cerr << "No input device available" << std::endl;
            Pa_Terminate();
            return false;
        }

        if (outputDevice == paNoDevice)
        {
            std::cerr << "No output device available" << std::endl;
            Pa_Terminate();
            return false;
        }

        const PaDeviceInfo* inputInfo = Pa_GetDeviceInfo(inputDevice);
        const PaDeviceInfo* outputInfo = Pa_GetDeviceInfo(outputDevice);

        std::cout << "\n=== Link Audio Client ===" << std::endl;
        std::cout << "Input Device [" << inputDevice << "]: " << inputInfo->name << std::endl;
        std::cout << "  Max Input Channels: " << inputInfo->maxInputChannels << std::endl;
        std::cout << "Output Device [" << outputDevice << "]: " << outputInfo->name << std::endl;
        std::cout << "  Max Output Channels: " << outputInfo->maxOutputChannels << std::endl;

        // Configure input stream parameters
        PaStreamParameters inputParameters;
        inputParameters.device = inputDevice;
        inputParameters.channelCount = INPUT_CHANNELS;
        inputParameters.sampleFormat = paFloat32;
        inputParameters.suggestedLatency = inputInfo->defaultLowInputLatency;
        inputParameters.hostApiSpecificStreamInfo = nullptr;

        // Open input stream
        err = Pa_OpenStream(
            &inputStream_,
            &inputParameters,
            nullptr,
            SAMPLE_RATE,
            framesPerBuffer_,
            paClipOff,
            &LinkAudioClient::audioInputCallback,
            this);

        if (err != paNoError)
        {
            std::cerr << "Failed to open input stream: " << Pa_GetErrorText(err) << std::endl;
            Pa_Terminate();
            return false;
        }

        // Configure output stream parameters
        PaStreamParameters outputParameters;
        outputParameters.device = outputDevice;
        outputParameters.channelCount = OUTPUT_CHANNELS;
        outputParameters.sampleFormat = paFloat32;
        outputParameters.suggestedLatency = outputInfo->defaultLowOutputLatency;
        outputParameters.hostApiSpecificStreamInfo = nullptr;

        // Open output stream
        err = Pa_OpenStream(
            &outputStream_,
            nullptr,
            &outputParameters,
            SAMPLE_RATE,
            framesPerBuffer_,
            paClipOff,
            &LinkAudioClient::audioOutputCallback,
            this);

        if (err != paNoError)
        {
            std::cerr << "Failed to open output stream: " << Pa_GetErrorText(err) << std::endl;
            Pa_CloseStream(inputStream_);
            Pa_Terminate();
            return false;
        }

        std::cout << "\nConfiguration:" << std::endl;
        std::cout << "  Sample Rate: " << SAMPLE_RATE << " Hz" << std::endl;
        std::cout << "  Buffer Size: " << framesPerBuffer_ << " frames" << std::endl;
        std::cout << "  Input Channels: " << INPUT_CHANNELS << " (mono)" << std::endl;
        std::cout << "  Output Channels: " << OUTPUT_CHANNELS << " (stereo)" << std::endl;
        std::cout << "  Link enabled: " << (linkAudio_.isEnabled() ? "Yes" : "No") << std::endl;
        std::cout << "  LinkAudio enabled: " << (linkAudio_.isLinkAudioEnabled() ? "Yes" : "No") << std::endl;
        std::cout << std::endl;

        return true;
    }

    bool start()
    {
        if (running_)
        {
            return true;
        }

        PaError err = Pa_StartStream(inputStream_);
        if (err != paNoError)
        {
            std::cerr << "Failed to start input stream: " << Pa_GetErrorText(err) << std::endl;
            return false;
        }

        err = Pa_StartStream(outputStream_);
        if (err != paNoError)
        {
            std::cerr << "Failed to start output stream: " << Pa_GetErrorText(err) << std::endl;
            Pa_StopStream(inputStream_);
            return false;
        }

        running_ = true;
        std::cout << "Audio streaming started" << std::endl;
        return true;
    }

    void stop()
    {
        if (!running_)
        {
            return;
        }

        running_ = false;

        // Clean up sources
        {
            std::lock_guard<std::mutex> lock(sourcesMutex_);
            sources_.clear();
        }

        // Clean up sink
        if (sink_)
        {
            sink_.reset();
        }

        if (inputStream_)
        {
            Pa_StopStream(inputStream_);
            Pa_CloseStream(inputStream_);
            inputStream_ = nullptr;
        }

        if (outputStream_)
        {
            Pa_StopStream(outputStream_);
            Pa_CloseStream(outputStream_);
            outputStream_ = nullptr;
        }

        std::cout << "Audio streaming stopped" << std::endl;
    }

    void togglePlayback()
    {
        const auto sessionState = linkAudio_.captureAppSessionState();
        const bool isPlaying = sessionState.isPlaying();
        const auto hostTime = linkAudio_.clock().micros();

        auto newState = linkAudio_.captureAppSessionState();
        newState.setIsPlaying(!isPlaying, hostTime);
        linkAudio_.commitAppSessionState(newState);

        std::cout << "Playback " << (!isPlaying ? "started" : "stopped") << std::endl;
    }

    void setTempo(double bpm)
    {
        const auto hostTime = linkAudio_.clock().micros();
        auto sessionState = linkAudio_.captureAppSessionState();
        sessionState.setTempo(bpm, hostTime);
        linkAudio_.commitAppSessionState(sessionState);
        std::cout << "Tempo set to: " << bpm << " BPM" << std::endl;
    }

    void printStatus()
    {
        const auto sessionState = linkAudio_.captureAppSessionState();
        const auto hostTime = linkAudio_.clock().micros();

        std::cout << "\n=== Link Status ===" << std::endl;
        std::cout << "Link Enabled: " << (linkAudio_.isEnabled() ? "Yes" : "No") << std::endl;
        std::cout << "LinkAudio Enabled: " << (linkAudio_.isLinkAudioEnabled() ? "Yes" : "No") << std::endl;
        std::cout << "Peers: " << linkAudio_.numPeers() << std::endl;
        std::cout << "Tempo: " << sessionState.tempo() << " BPM" << std::endl;
        std::cout << "Playing: " << (sessionState.isPlaying() ? "Yes" : "No") << std::endl;
        std::cout << "Beat: " << sessionState.beatAtTime(hostTime, QUANTUM) << std::endl;
        std::cout << "Start/Stop Sync: "
                  << (linkAudio_.isStartStopSyncEnabled() ? "Enabled" : "Disabled") << std::endl;

        // Show buffer status
        {
            std::lock_guard<std::mutex> lock(networkBufferMutex_);
            size_t available = (networkBufferWriteIndex_ >= networkBufferReadIndex_)
                ? (networkBufferWriteIndex_ - networkBufferReadIndex_)
                : (networkAudioBuffer_.size() - networkBufferReadIndex_ + networkBufferWriteIndex_);
            std::cout << "\n=== Audio Buffer Status ===" << std::endl;
            std::cout << "Network buffer fill: " << available << " / "
                      << networkAudioBuffer_.size() << " samples" << std::endl;
            std::cout << "Buffer usage: " << (available * 100 / networkAudioBuffer_.size()) << "%" << std::endl;
        }

        // Show available channels
        auto channels = linkAudio_.channels();
        std::cout << "\n=== Available Audio Channels ===" << std::endl;
        if (channels.empty())
        {
            std::cout << "No audio channels available" << std::endl;
            std::cout << "\n⚠️  To receive audio, make sure the sending device:" << std::endl;
            std::cout << "    1. Has Link enabled" << std::endl;
            std::cout << "    2. Has LinkAudio enabled in Link preferences" << std::endl;
            std::cout << "    3. Has 'Send Master' or track sending enabled" << std::endl;
        }
        else
        {
            for (const auto& channel : channels)
            {
                std::cout << "  Channel: " << channel.name << std::endl;
                std::cout << "    Peer: " << channel.peerName << std::endl;
                std::cout << "    ID: " << channel.id << std::endl;

                std::lock_guard<std::mutex> lock(sourcesMutex_);
                bool subscribed = sources_.find(channel.id) != sources_.end();
                std::cout << "    Subscribed: " << (subscribed ? "✓ Yes" : "✗ No") << std::endl;
            }
        }

        std::cout << "\nAuto-subscribe mode: " << (autoSubscribeChannels_ ? "ENABLED" : "DISABLED") << std::endl;
        std::cout << "Total active sources: " << sources_.size() << std::endl;

        // Diagnostic help
        if (!channels.empty() && sources_.size() > 0)
        {
            std::lock_guard<std::mutex> lock(networkBufferMutex_);
            size_t available = (networkBufferWriteIndex_ >= networkBufferReadIndex_)
                ? (networkBufferWriteIndex_ - networkBufferReadIndex_)
                : (networkAudioBuffer_.size() - networkBufferReadIndex_ + networkBufferWriteIndex_);

            if (available == 0)
            {
                std::cout << "\n⚠️  WARNING: Channels are subscribed but NO audio is being received!" << std::endl;
                std::cout << "   This means the sending device ('" << channels[0].peerName << "') is NOT sending audio packets." << std::endl;
                std::cout << "\n   On the sending device ('" << channels[0].peerName << "'), check:" << std::endl;
                std::cout << "   1. Is the transport/playback PLAYING (not stopped)?" << std::endl;
                std::cout << "   2. Is 'Send Master' or equivalent setting ENABLED?" << std::endl;
                std::cout << "   3. Is there actual AUDIO playing on the master/main track?" << std::endl;
                std::cout << "   4. Is LinkAudio ENABLED in Link preferences?" << std::endl;
                std::cout << "\n   If all above are correct, check firewall/network:" << std::endl;
                std::cout << "   5. Firewall might be blocking UDP audio packets" << std::endl;
                std::cout << "   6. Both devices must be on the same local network" << std::endl;
            }
        }
        std::cout << std::endl;
    }

    void toggleSending()
    {
        sendingAudio_ = !sendingAudio_;

        if (sendingAudio_)
        {
            // Create sink to send local microphone audio
            const size_t maxSamples = framesPerBuffer_ * OUTPUT_CHANNELS;
            sink_ = std::make_unique<ableton::LinkAudioSink>(
                linkAudio_, "Microphone", maxSamples);
            std::cout << "Started sending local audio to Link session" << std::endl;
        }
        else
        {
            sink_.reset();
            std::cout << "Stopped sending local audio" << std::endl;
        }
    }

    void selectChannel()
    {
        // Switch to manual mode
        autoSubscribeChannels_ = false;

        // Get available channels
        auto channels = linkAudio_.channels();

        if (channels.empty())
        {
            std::cout << "\nNo audio channels available from Link peers." << std::endl;
            std::cout << "Make sure Ableton Live (or another Link device) is:" << std::endl;
            std::cout << "  1. Connected to Link" << std::endl;
            std::cout << "  2. Has LinkAudio enabled" << std::endl;
            std::cout << "  3. Is sending audio (e.g., 'Send Master' enabled)" << std::endl;
            std::cout << std::endl;
            return;
        }

        // Clear existing sources
        {
            std::lock_guard<std::mutex> lock(sourcesMutex_);
            sources_.clear();
        }

        std::cout << "\n=== Select Audio Channel to Receive ===" << std::endl;
        std::cout << "Available channels:" << std::endl;

        // Display channels with numbers
        for (size_t i = 0; i < channels.size(); ++i)
        {
            std::cout << "  " << (i + 1) << ". " << channels[i].name
                      << " from " << channels[i].peerName << std::endl;
        }

        std::cout << "\nEnter channel number (1-" << channels.size() << "): ";

        int selection;
        std::cin >> selection;
        std::cin.ignore();

        if (selection < 1 || selection > static_cast<int>(channels.size()))
        {
            std::cout << "Invalid selection. Cancelled." << std::endl;
            return;
        }

        // Subscribe to selected channel
        const auto& selectedChannel = channels[selection - 1];

        {
            std::lock_guard<std::mutex> lock(sourcesMutex_);
            try
            {
                sources_[selectedChannel.id] = std::make_unique<ableton::LinkAudioSource>(
                    linkAudio_,
                    selectedChannel.id,
                    [this, channelId = selectedChannel.id, channelName = selectedChannel.name]
                    (ableton::LinkAudioSource::BufferHandle buffer) {
                       // std::cout << "[CALLBACK] ✓ Audio callback invoked for: "
                       //           << channelName << std::endl;
                       // onAudioReceived(std::move(buffer), channelId, channelName);
                    });
                std::cout << "[DEBUG] ✓ Successfully created LinkAudioSource for: "
                          << selectedChannel.name << std::endl;
                std::cout << "[DEBUG] Callback is set up and waiting for audio packets..." << std::endl;
            }
            catch (const std::exception& e)
            {
                std::cerr << "[ERROR] Failed to create LinkAudioSource: " << e.what() << std::endl;
                return;
            }
        }

        std::cout << "\n✓ Now receiving audio from: " << selectedChannel.name
                  << " (" << selectedChannel.peerName << ")" << std::endl;
        std::cout << "Note: Auto-subscribe is now disabled. Use 'r' again to change channels." << std::endl;
        std::cout << std::endl;
    }

    void selectInputDevice()
    {
        listAudioDevices();

        std::cout << "Enter input device number: ";
        int device;
        std::cin >> device;
        std::cin.ignore();

        const PaDeviceInfo* deviceInfo = Pa_GetDeviceInfo(device);
        if (!deviceInfo || deviceInfo->maxInputChannels == 0)
        {
            std::cout << "Invalid input device. Cancelled." << std::endl;
            return;
        }

        std::cout << "\nRestarting with input device: " << deviceInfo->name << std::endl;

        bool wasRunning = running_;
        if (wasRunning)
        {
            stop();
        }

        inputDeviceIndex_ = device;

        if (!initialize())
        {
            std::cerr << "Failed to reinitialize with new input device" << std::endl;
            return;
        }

        if (wasRunning)
        {
            start();
        }

        std::cout << "✓ Input device changed successfully" << std::endl;
    }

    void selectOutputDevice()
    {
        listAudioDevices();

        std::cout << "Enter output device number: ";
        int device;
        std::cin >> device;
        std::cin.ignore();

        const PaDeviceInfo* deviceInfo = Pa_GetDeviceInfo(device);
        if (!deviceInfo || deviceInfo->maxOutputChannels == 0)
        {
            std::cout << "Invalid output device. Cancelled." << std::endl;
            return;
        }

        std::cout << "\nRestarting with output device: " << deviceInfo->name << std::endl;

        bool wasRunning = running_;
        if (wasRunning)
        {
            stop();
        }

        outputDeviceIndex_ = device;

        if (!initialize())
        {
            std::cerr << "Failed to reinitialize with new output device" << std::endl;
            return;
        }

        if (wasRunning)
        {
            start();
        }

        std::cout << "✓ Output device changed successfully" << std::endl;
    }

    bool isRunning() const { return running_; }

private:
    void onChannelsChanged()
    {
        auto channels = linkAudio_.channels();
        std::cout << "\n*** Audio channels changed ***" << std::endl;
        std::cout << "Available channels: " << channels.size() << std::endl;

        // Debug: Show detailed channel information
        for (const auto& channel : channels)
        {
            std::cout << "  [DEBUG] Channel ID: " << channel.id
                      << ", Name: " << channel.name
                      << ", Peer: " << channel.peerName << std::endl;
        }

        std::lock_guard<std::mutex> lock(sourcesMutex_);

        // Subscribe to all new channels only if auto-subscribe is enabled
        if (autoSubscribeChannels_)
        {
            for (const auto& channel : channels)
            {
                if (sources_.find(channel.id) == sources_.end())
                {
                    std::cout << "  Auto-subscribing to: " << channel.name
                              << " from " << channel.peerName << std::endl;

                    // Create source to receive audio from this channel
                    try
                    {
                        sources_[channel.id] = std::make_unique<ableton::LinkAudioSource>(
                            linkAudio_,
                            channel.id,
                            [this, channelId = channel.id, channelName = channel.name]
                            (ableton::LinkAudioSource::BufferHandle buffer) {
                          /*      std::cout << "[CALLBACK] ✓ Audio callback invoked for: "
                                          << channelName << std::endl;
                                onAudioReceived(std::move(buffer), channelId, channelName);*/
                            });
                        std::cout << "  [DEBUG] ✓ Successfully created LinkAudioSource for: "
                                  << channel.name << std::endl;
                        std::cout << "  [DEBUG] Callback is set up and waiting for audio packets..." << std::endl;
                    }
                    catch (const std::exception& e)
                    {
                        std::cerr << "  [ERROR] Failed to create LinkAudioSource: "
                                  << e.what() << std::endl;
                    }
                }
                else
                {
                    std::cout << "  [DEBUG] Already subscribed to: " << channel.name << std::endl;
                }
            }
        }
        else
        {
            // In manual mode, just list the channels
            for (const auto& channel : channels)
            {
                std::cout << "  Available: " << channel.name
                          << " from " << channel.peerName << std::endl;
            }
        }

        // Remove sources for channels that disappeared
        auto it = sources_.begin();
        while (it != sources_.end())
        {
            bool found = false;
            for (const auto& channel : channels)
            {
                if (channel.id == it->first)
                {
                    found = true;
                    break;
                }
            }

            if (!found)
            {
                std::cout << "  Removing source for channel: " << it->first << std::endl;
                it = sources_.erase(it);
            }
            else
            {
                ++it;
            }
        }

        std::cout << "Active audio sources: " << sources_.size() << std::endl;
        std::cout << "[DEBUG] Auto-subscribe mode: " << (autoSubscribeChannels_ ? "ENABLED" : "DISABLED") << std::endl;
        std::cout << std::endl;
    }

    void onAudioReceived(ableton::LinkAudioSource::BufferHandle buffer,
                         const ableton::ChannelId& channelId,
                         const std::string& channelName)
    {
        // Convert int16_t samples to float and write to network buffer
        const size_t numSamples = buffer.info.numFrames * buffer.info.numChannels;

        std::lock_guard<std::mutex> lock(networkBufferMutex_);

        for (size_t i = 0; i < numSamples; ++i)
        {
            // Convert int16_t to float (-1.0 to 1.0)
            float sample = static_cast<float>(buffer.samples[i]) / 32768.0f;

            networkAudioBuffer_[networkBufferWriteIndex_] = sample;
            networkBufferWriteIndex_ =
                (networkBufferWriteIndex_ + 1) % networkAudioBuffer_.size();
        }

        // Debug: Log when audio is received (throttled)
        static size_t receiveCount = 0;
        static auto lastLog = std::chrono::steady_clock::now();
        receiveCount++;

        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - lastLog).count();

        if (receiveCount == 1 || elapsed >= 2)
        {
            size_t available = (networkBufferWriteIndex_ >= networkBufferReadIndex_)
                ? (networkBufferWriteIndex_ - networkBufferReadIndex_)
                : (networkAudioBuffer_.size() - networkBufferReadIndex_ + networkBufferWriteIndex_);
            std::cout << "[DEBUG] ✓ Received audio from '" << channelName << "': "
                      << numSamples << " samples, "
                      << buffer.info.numFrames << " frames, "
                      << buffer.info.numChannels << " channels, "
                      << "buffer fill: " << available << " samples" << std::endl;
            lastLog = now;
        }
    }

    // Audio input callback - captures audio from microphone and sends to Link
    static int audioInputCallback(
        const void* inputBuffer,
        void* outputBuffer,
        unsigned long framesPerBuffer,
        const PaStreamCallbackTimeInfo* timeInfo,
        PaStreamCallbackFlags statusFlags,
        void* userData)
    {
        auto* client = static_cast<LinkAudioClient*>(userData);
        const auto* in = static_cast<const float*>(inputBuffer);

        if (inputBuffer == nullptr)
        {
            return paContinue;
        }

        // Get Link session state
        const auto hostTime = client->linkAudio_.clock().micros();
        const auto sessionState = client->linkAudio_.captureAudioSessionState();
        const double beatTime = sessionState.beatAtTime(hostTime, QUANTUM);
        const bool isPlaying = sessionState.isPlaying();

        // Send audio to Link session if sink is active (when 'm' is pressed)
        if (isPlaying && client->sink_ && client->sendingAudio_)
        {
            ableton::LinkAudioSink::BufferHandle sinkBuffer(*client->sink_);
            if (sinkBuffer)
            {
                // Convert float to int16_t and send to Link
                for (size_t i = 0; i < framesPerBuffer; ++i)
                {
                    const float sample = in[i];
                    const int16_t sample16 = static_cast<int16_t>(
                        std::max(-1.0f, std::min(1.0f, sample)) * 32767.0f);

                    // Mono - write same sample to buffer
                    sinkBuffer.samples[i] = sample16;
                }

                sinkBuffer.commit(sessionState, beatTime, QUANTUM,
                                framesPerBuffer, 1, SAMPLE_RATE);
            }
        }

        return paContinue;
    }

    // Audio output callback - plays audio from network (Link) only
    static int audioOutputCallback(
        const void* inputBuffer,
        void* outputBuffer,
        unsigned long framesPerBuffer,
        const PaStreamCallbackTimeInfo* timeInfo,
        PaStreamCallbackFlags statusFlags,
        void* userData)
    {
        auto* client = static_cast<LinkAudioClient*>(userData);
        auto* out = static_cast<float*>(outputBuffer);

        // Get Link session state
        const auto hostTime = client->linkAudio_.clock().micros();
        const auto sessionState = client->linkAudio_.captureAudioSessionState();
        const bool isPlaying = sessionState.isPlaying();

        if (isPlaying)
        {
            const size_t samples = framesPerBuffer * OUTPUT_CHANNELS;

            // Check if we have network audio available
            bool hasNetworkAudio = false;
            {
                std::lock_guard<std::mutex> lock(client->networkBufferMutex_);
                // Check if we have at least one buffer's worth of data
                size_t available = (client->networkBufferWriteIndex_ >= client->networkBufferReadIndex_)
                    ? (client->networkBufferWriteIndex_ - client->networkBufferReadIndex_)
                    : (client->networkAudioBuffer_.size() - client->networkBufferReadIndex_ + client->networkBufferWriteIndex_);

                hasNetworkAudio = available >= samples;
            }

            if (hasNetworkAudio)
            {
                // Play network audio (from Link session)
                std::lock_guard<std::mutex> lock(client->networkBufferMutex_);
                for (size_t i = 0; i < samples; ++i)
                {
                    out[i] = client->networkAudioBuffer_[client->networkBufferReadIndex_];
                    client->networkBufferReadIndex_ =
                        (client->networkBufferReadIndex_ + 1) % client->networkAudioBuffer_.size();
                }

                // Debug: Log when audio is playing (throttled)
                static size_t playCount = 0;
                playCount++;
                if (playCount % 100 == 0)
                {
                    std::cout << "[DEBUG] Playing network audio, samples: " << samples << std::endl;
                }
            }
            else
            {
                // No network audio available - output silence
                // (Prevents feedback from local microphone)
                std::memset(out, 0, samples * sizeof(float));

                // Debug: Log when no audio is available (throttled)
                static size_t silenceCount = 0;
                silenceCount++;
                if (silenceCount % 500 == 0)
                {
                    std::cout << "[DEBUG] No network audio available, outputting silence" << std::endl;
                }
            }
        }
        else
        {
            // Not playing, output silence
            std::memset(out, 0, framesPerBuffer * OUTPUT_CHANNELS * sizeof(float));
        }

        return paContinue;
    }

    ableton::LinkAudio linkAudio_;
    std::atomic<bool> running_;
    PaStream* inputStream_;
    PaStream* outputStream_;
    unsigned int framesPerBuffer_;
    PaDeviceIndex inputDeviceIndex_;
    PaDeviceIndex outputDeviceIndex_;

    // Local audio (from microphone)
    std::vector<float> localAudioBuffer_;
    std::mutex localBufferMutex_;
    size_t localBufferReadIndex_;
    size_t localBufferWriteIndex_;

    // Network audio (from Link session)
    std::vector<float> networkAudioBuffer_;
    std::mutex networkBufferMutex_;
    size_t networkBufferReadIndex_;
    size_t networkBufferWriteIndex_;

    // Audio sources (receiving from peers)
    std::map<ableton::ChannelId, std::unique_ptr<ableton::LinkAudioSource>> sources_;
    std::mutex sourcesMutex_;

    // Audio sink (sending to peers)
    std::unique_ptr<ableton::LinkAudioSink> sink_;
    std::atomic<bool> sendingAudio_;

    // Channel subscription mode
    bool autoSubscribeChannels_;
};

void printHelp()
{
    std::cout << "Commands:" << std::endl;
    std::cout << "  [Space/Enter] - Toggle playback start/stop" << std::endl;
    std::cout << "  s - Show status and available channels" << std::endl;
    std::cout << "  r - Select specific channel to receive audio from" << std::endl;
    std::cout << "  i - Select input device (microphone)" << std::endl;
    std::cout << "  o - Select output device (speakers)" << std::endl;
    std::cout << "  t - Set tempo" << std::endl;
    std::cout << "  m - Toggle sending microphone to Link session" << std::endl;
    std::cout << "  h - Show this help" << std::endl;
    std::cout << "  q - Quit" << std::endl;
    std::cout << std::endl;
}

void printUsage(const char* programName)
{
    std::cout << "Usage: " << programName << " [options]" << std::endl;
    std::cout << "Options:" << std::endl;
    std::cout << "  -b, --buffer-size <frames>    Set audio buffer size (default: 256)" << std::endl;
    std::cout << "                                Larger values (512, 1024) reduce glitches but add latency" << std::endl;
    std::cout << "  -i, --input-device <index>    Set input device by index (use --list-devices to see)" << std::endl;
    std::cout << "  -o, --output-device <index>   Set output device by index (use --list-devices to see)" << std::endl;
    std::cout << "  -l, --list-devices            List all available audio devices and exit" << std::endl;
    std::cout << "  -h, --help                    Show this help message" << std::endl;
    std::cout << std::endl;
}

int main(int argc, char* argv[])
{
    unsigned int bufferSize = 256;  // Default buffer size
    PaDeviceIndex inputDevice = paNoDevice;  // Default: use system default
    PaDeviceIndex outputDevice = paNoDevice;  // Default: use system default
    bool listDevices = false;

    // Parse command-line arguments
    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help")
        {
            printUsage(argv[0]);
            return 0;
        }
        else if (arg == "-l" || arg == "--list-devices")
        {
            listDevices = true;
        }
        else if (arg == "-b" || arg == "--buffer-size")
        {
            if (i + 1 < argc)
            {
                bufferSize = std::atoi(argv[++i]);
                if (bufferSize < 64 || bufferSize > 4096)
                {
                    std::cerr << "Error: Buffer size must be between 64 and 4096 frames" << std::endl;
                    return 1;
                }
            }
            else
            {
                std::cerr << "Error: --buffer-size requires an argument" << std::endl;
                printUsage(argv[0]);
                return 1;
            }
        }
        else if (arg == "-i" || arg == "--input-device")
        {
            if (i + 1 < argc)
            {
                inputDevice = std::atoi(argv[++i]);
            }
            else
            {
                std::cerr << "Error: --input-device requires an argument" << std::endl;
                printUsage(argv[0]);
                return 1;
            }
        }
        else if (arg == "-o" || arg == "--output-device")
        {
            if (i + 1 < argc)
            {
                outputDevice = std::atoi(argv[++i]);
            }
            else
            {
                std::cerr << "Error: --output-device requires an argument" << std::endl;
                printUsage(argv[0]);
                return 1;
            }
        }
        else
        {
            std::cerr << "Error: Unknown option: " << arg << std::endl;
            printUsage(argv[0]);
            return 1;
        }
    }

    // If --list-devices was specified, just list devices and exit
    if (listDevices)
    {
        Pa_Initialize();
        LinkAudioClient tempClient;
        tempClient.listAudioDevices();
        Pa_Terminate();
        return 0;
    }

    LinkAudioClient client(bufferSize, inputDevice, outputDevice);

    if (!client.initialize())
    {
        std::cerr << "Failed to initialize audio client" << std::endl;
        return 1;
    }

    if (!client.start())
    {
        std::cerr << "Failed to start audio client" << std::endl;
        return 1;
    }

    printHelp();
    client.printStatus();

    std::cout << "Ready! Connect other Link-enabled devices to share audio." << std::endl;
    std::cout << "(Press Enter to start playback, 'h' for help)" << std::endl;

    // Main loop
    std::string input;
    while (client.isRunning())
    {
        std::getline(std::cin, input);

        if (input.empty() || input == " ")
        {
            client.togglePlayback();
        }
        else if (input == "q" || input == "Q")
        {
            break;
        }
        else if (input == "s" || input == "S")
        {
            client.printStatus();
        }
        else if (input == "r" || input == "R")
        {
            client.selectChannel();
        }
        else if (input == "i" || input == "I")
        {
            client.selectInputDevice();
        }
        else if (input == "o" || input == "O")
        {
            client.selectOutputDevice();
        }
        else if (input == "m" || input == "M")
        {
            client.toggleSending();
        }
        else if (input == "t" || input == "T")
        {
            std::cout << "Enter tempo (BPM): ";
            double tempo;
            std::cin >> tempo;
            std::cin.ignore();
            if (tempo > 20 && tempo < 999)
            {
                client.setTempo(tempo);
            }
            else
            {
                std::cout << "Invalid tempo. Please enter a value between 20 and 999." << std::endl;
            }
        }
        else if (input == "h" || input == "H")
        {
            printHelp();
        }
    }

    std::cout << "\nShutting down..." << std::endl;
    return 0;
}
