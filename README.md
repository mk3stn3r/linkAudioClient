# Link Audio Client

A C++ program that receives audio from Link-enabled devices (like Ableton Live) and plays it through your speakers, while also allowing you to send your microphone audio to other Link devices.

## Features

- **LinkAudio Integration**: Full support for Ableton LinkAudio protocol
- **Receive Audio from Link Devices**: Automatically discovers and receives audio from peers (e.g., Ableton Live's master track)
- **Selective Channel Reception**: Choose specific tracks/channels to receive (press 'r' to select)
- **Flexible Device Selection**: Choose input/output devices at runtime (press 'i' or 'o') or via command-line
- **Send Microphone Audio**: Optionally broadcast your microphone to other Link devices
- **Automatic Channel Discovery**: Subscribes to all available audio channels (or manually select specific ones)
- **No Feedback**: Microphone never plays locally, preventing feedback loops
- **Tempo Synchronization**: Automatically syncs with the Link session tempo
- **Start/Stop Sync**: Synchronized playback control across all devices
- **Real-time Processing**: Low-latency audio streaming with configurable buffer size
- **Debug Output**: Built-in diagnostics to troubleshoot audio reception issues

## Prerequisites

### macOS

```bash
# Install Homebrew if not already installed
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"

# Install dependencies
brew install portaudio cmake
```

### Linux (Ubuntu/Debian)

```bash
sudo apt-get update
sudo apt-get install -y portaudio19-dev cmake build-essential git
```

### Windows

1. Install [CMake](https://cmake.org/download/)
2. Install [PortAudio](http://www.portaudio.com/) (or use vcpkg: `vcpkg install portaudio`)
3. Install a C compiler (Visual Studio Build Tools or MinGW)

## Setup

### 1. Clone the Ableton Link SDK

```bash
git clone https://github.com/Ableton/link.git
```

### 2. Build the Project

```bash
# Create build directory
mkdir build
cd build

# Configure with CMake
cmake .. -DLINK_SDK_PATH=../link

# Build
cmake --build .
```

The executable will be in `build/bin/link_audio_client`

## Usage

### Running the Client

```bash
# Run with default settings (256 frame buffer)
./build/bin/link_audio_client

# Run with custom buffer size (recommended for network audio)
./build/bin/link_audio_client --buffer-size 512

# List all available audio devices
./build/bin/link_audio_client --list-devices

# Run with specific input and output devices
./build/bin/link_audio_client --input-device 0 --output-device 1

# Combine options
./build/bin/link_audio_client --buffer-size 512 --input-device 0 --output-device 1

# Show all options
./build/bin/link_audio_client --help
```

### Command-Line Options

- `-b, --buffer-size <frames>`: Set audio buffer size (default: 256)
  - Larger values (512, 1024, 2048) reduce audio glitches but add latency
  - Recommended: 512 or 1024 for network audio streaming
  - Range: 64-4096 frames
- `-i, --input-device <index>`: Set input device by index (use --list-devices to see available devices)
- `-o, --output-device <index>`: Set output device by index (use --list-devices to see available devices)
- `-l, --list-devices`: List all available audio devices and exit
- `-h, --help`: Show help message

### Controls

- **Enter/Space**: Toggle playback start/stop (plays Link audio from peers, NOT your microphone)
- **s**: Show status and list available audio channels
- **r**: Select specific channel to receive audio from (e.g., select an Ableton track)
- **i**: Select input device (microphone) from available devices
- **o**: Select output device (speakers) from available devices
- **t**: Change tempo
- **m**: Toggle sending microphone audio to Link session (microphone never plays locally)
- **h**: Show help
- **q**: Quit the application

### What It Does

1. **Initialization**:
   - Opens the default audio input (mono microphone) and output (stereo speakers)
   - Connects to the Link session on your network
   - Enables LinkAudio for peer-to-peer audio streaming
   - Sets initial tempo to 120 BPM

2. **Channel Discovery**:
   - Automatically detects when other Link devices publish audio channels
   - **Auto mode** (default): Subscribes to all available channels (e.g., Ableton Live's master output)
   - **Manual mode**: Press 'r' to select a specific channel from available tracks
   - Displays notifications when channels appear or disappear

3. **Audio Reception** (Primary Feature):
   - Receives audio from Link peers (like Ableton Live's master track)
   - Converts int16 audio to float and buffers it
   - Plays ONLY network audio through your speakers with Link-synchronized timing
   - **No local microphone playback** - prevents feedback loops
   - **Selective reception**: Use 'r' to choose which track/channel to receive
   - Press Space/Enter to start/stop playback of Link audio

4. **Audio Transmission** (Optional):
   - Press 'm' to enable sending your microphone to the Link session
   - Other Link devices can then subscribe to your audio channel
   - Converts float audio to int16 for network transmission
   - **Microphone is never played locally** - only sent to Link peers

5. **Link Synchronization**:
   - Automatically discovers other Link-enabled devices on the network
   - Syncs tempo changes across all connected devices
   - Coordinates start/stop playback states
   - Uses quantum (4 beats) for beat-aligned audio streaming

## Configuration

### Command-Line Configuration

The buffer size can be configured at runtime using the `--buffer-size` option:

```bash
# Lower latency, may have glitches (especially with 'm' toggle)
./build/bin/link_audio_client --buffer-size 256

# Balanced (recommended for most use cases)
./build/bin/link_audio_client --buffer-size 512

# Higher stability, higher latency
./build/bin/link_audio_client --buffer-size 1024
```

### Source Code Constants

You can also modify these constants in `link_audio_client.cpp`:

```c
constexpr unsigned int SAMPLE_RATE = 44100;      // Audio sample rate (Hz)
constexpr unsigned int INPUT_CHANNELS = 1;       // Mono input (microphone)
constexpr unsigned int OUTPUT_CHANNELS = 2;      // Stereo output (speakers)
constexpr double QUANTUM = 4.0;                  // Beat quantum for sync
```

## How to Test with Ableton Live

1. **List Available Devices** (optional):
   ```bash
   ./build/bin/link_audio_client --list-devices
   ```
   Note the device indices for your preferred input/output devices.

2. **Start the Link Audio Client**:
   ```bash
   # With default devices
   ./build/bin/link_audio_client --buffer-size 512

   # Or with specific devices
   ./build/bin/link_audio_client --buffer-size 512 --input-device 0 --output-device 1
   ```

3. **Configure Ableton Live** (version 11.2+ with Link Audio support):
   - Open Ableton Live
   - Open Preferences (Cmd+, on Mac, Ctrl+, on Windows)
   - Go to the "Link" section
   - **Enable Link** (orange Link button in top bar should be lit)
   - **Check "Link Audio"** checkbox (critical - this enables audio streaming)
   - **Check "Send Master"** checkbox (this sends the master track audio)
   - Close preferences
   - Play some audio in Ableton (start transport)

4. **Watch for Channel Discovery**:
   - The client will automatically detect Ableton Live's audio channel
   - You'll see:
     ```
     *** Audio channels changed ***
     Available channels: 1
       [DEBUG] Channel ID: ..., Name: Master, Peer: Ableton Live
       Auto-subscribing to: Master from Ableton Live
       [DEBUG] Successfully created LinkAudioSource for: Master
     Active audio sources: 1
     ```

5. **Start Playback**:
   - Press Enter/Space in the client to start playback
   - **If working correctly**, you'll see:
     ```
     Playback started
     [DEBUG] ✓ Received audio from 'Master': 512 samples, 256 frames, 2 channels, buffer fill: 1024 samples
     [DEBUG] Playing network audio, samples: 512
     ```
   - You should hear Ableton Live's master output through your speakers!

   - **If NOT working**, you'll see:
     ```
     Playback started
     [DEBUG] No network audio available, outputting silence
     [DEBUG] No network audio available, outputting silence
     ...
     ```
   - This means audio is not being received - see troubleshooting below

6. **Optional - Select Specific Track**:
   - Press 'r' to see all available audio channels from Ableton
   - Select a specific track to monitor

7. **Optional - Send Your Microphone**:
   - Press 'm' to start sending microphone audio to Link
   - In Ableton Live, you can receive this audio channel

8. **Optional - Change Devices**:
   - Press 'i' to select a different input device
   - Press 'o' to select a different output device

6. **Optional - Select Specific Channel**:
   - Press 'r' to select a specific audio channel
   - The client will show all available channels/tracks
   - Enter the number of the track you want to receive
   - Only that selected channel will play through your speakers
   - This is useful if Ableton is sending multiple tracks and you only want one

## Example Session

### Auto Mode (Default)
```
=== Link Audio Client ===
Input Device: MacBook Pro Microphone
Output Device: MacBook Pro Speakers

*** Audio channels changed ***
Available channels: 1
  Auto-subscribing to: Master from Ableton Live
Active audio sources: 1

Playback started
[Now playing Ableton Live's audio through speakers]
```

### Manual Channel Selection (Press 'r')
```
=== Select Audio Channel to Receive ===
Available channels:
  1. Master from Ableton Live
  2. Drums from Ableton Live
  3. Bass from Ableton Live

Enter channel number (1-3): 2

✓ Now receiving audio from: Drums (Ableton Live)
Note: Auto-subscribe is now disabled. Use 'r' again to change channels.

Playback started
[Now playing only the Drums track through speakers]
```

### Device Selection (Press 'i' or 'o')
```
# Press 'i' for input device selection
=== Available Audio Devices ===

Input Devices:
  [0] MacBook Pro Microphone (default)
      Channels: 1, Sample Rate: 44100 Hz
  [2] USB Audio Device
      Channels: 2, Sample Rate: 48000 Hz

Output Devices:
  [1] MacBook Pro Speakers (default)
      Channels: 2, Sample Rate: 44100 Hz
  [3] HDMI Audio
      Channels: 8, Sample Rate: 48000 Hz

Enter input device number: 2

Restarting with input device: USB Audio Device
✓ Input device changed successfully
```

```
=== Link Audio Client ===
Input Device: MacBook Pro Microphone
Output Device: MacBook Pro Speakers

*** Audio channels changed ***
Available channels: 1
  Subscribing to: Master from Ableton Live
Active audio sources: 1

Playback started
[Now playing Ableton Live's audio through speakers]
```

## Understanding Debug Messages

The client outputs debug messages to help diagnose issues:

| Message | Meaning | Status |
|---------|---------|--------|
| `*** Audio channels changed ***` | Link peer appeared/disappeared | Info |
| `[DEBUG] Successfully created LinkAudioSource` | Subscribed to channel | ✓ Good |
| `[DEBUG] Callback is set up and waiting...` | Waiting for audio packets | Info |
| `[CALLBACK] ✓ Audio callback invoked` | **Audio packets arriving!** | ✓ Good |
| `[DEBUG] ✓ Received audio from 'Master'` | Audio being buffered | ✓ Good |
| `[DEBUG] Playing network audio` | Audio playing through speakers | ✓ Good |
| `[DEBUG] No network audio available` | Buffer empty, no audio to play | ✗ Problem |
| `⚠️ WARNING: ...NOT sending audio packets` | Sending device not transmitting | ✗ **Critical** |
| `Active audio sources: 0` | No channels subscribed | ✗ Problem |
| `Available channels: 0` | No Link peers sending audio | ✗ Problem |

**IMPORTANT**: If you never see `[CALLBACK]` messages, the sending device is NOT transmitting audio packets!

## Troubleshooting

### "No default input/output device"
- Check that your audio device is properly connected
- On macOS: System Preferences > Sound
- On Linux: Use `aplay -l` and `arecord -l` to list devices

### "Failed to create Link instance"
- Ensure the Link SDK is properly cloned and the path is correct
- Check that network permissions allow UDP multicast

### Audio glitches/dropouts (especially when toggling 'm')
- Increase buffer size for more stability (adds latency):
  ```bash
  ./build/bin/link_audio_client --buffer-size 512   # Try this first
  ./build/bin/link_audio_client --buffer-size 1024  # For maximum stability
  ```
- Decrease for lower latency (may cause glitches on slower systems):
  ```bash
  ./build/bin/link_audio_client --buffer-size 128
  ```

### Hearing feedback or echo
- **This should not happen anymore** - local microphone is never played through speakers
- If you still hear feedback, check:
  - Ableton Live's monitoring settings (make sure it's not monitoring the input)
  - Your system audio settings for any loopback routing
  - That you're not running multiple instances of the client

### Can't find other Link devices
- Ensure all devices are on the same network
- Check firewall settings allow Link communication (UDP port 20808)

### No channels available when pressing 'r'
- Make sure Ableton Live has LinkAudio enabled in Link preferences
- Verify "Send Master" or individual track sends are enabled in Ableton
- Check that Link is active in Ableton (orange Link button in top bar)
- Wait a few seconds after starting Ableton for channels to appear

### Can't hear audio even though channel is subscribed

**ROOT CAUSE**: If you see "Channel subscribed: ✓ Yes" but still get "[DEBUG] No network audio available", this means:

**The sending device is NOT transmitting audio packets over the network.**

This is the most common issue. The LinkAudioSource callback is never being invoked because no audio packets are arriving. Follow these steps to diagnose:

#### Step 1: Check Link Connection
- Press 's' to show status
- Check "Peers" count - should be > 0 if Ableton is connected
- Check "Playing" - should be "Yes" after pressing Space
- If no peers, ensure both devices are on the same network

#### Step 2: Check Available Channels
- Press 's' to show status
- Look at "=== Available Audio Channels ===" section
- If it shows "No audio channels available":
  - **In Ableton Live**: Open Preferences > Link
  - Enable "Link Audio"
  - Enable "Send Master" checkbox
  - Wait 5-10 seconds for the channel to appear
  - Press 's' again to verify the channel appears

#### Step 3: Check Subscription
- Press 's' to show status
- For each channel, check "Subscribed" field
- Should show "✓ Yes" if subscribed
- If "✗ No":
  - Press 'r' to manually select the channel
  - Or restart the client (auto-subscribe should work)

#### Step 4: Check for Callback Invocation
- **NEW: Look for `[CALLBACK]` messages**:
  - `[CALLBACK] ✓ Audio callback invoked for: Main` - Callback is working! ✓
  - If you DON'T see this message, **the sending device is NOT sending audio packets**

#### Step 5: Check Audio Reception
- **Look for debug messages** in the output:
  - `[DEBUG] ✓ Received audio from 'Master'` - Audio is being received ✓
  - `[DEBUG] Playing network audio` - Audio is playing ✓
  - `[DEBUG] No network audio available` - No audio in buffer ✗

- **If you see "[CALLBACK]" and "Received audio" messages**:
  - Audio is being received successfully!
  - Check your output device (press 'o')
  - Check speaker volume
  - Try increasing buffer size: `--buffer-size 1024`

- **If you DON'T see "[CALLBACK]" messages at all**:
  - **This is the problem!** The sending device is not transmitting audio
  - **On the SENDING device**, verify:
    - ☑ **"Send Master" checkbox is ENABLED** (most common issue!)
    - ☑ LinkAudio is enabled in Link preferences
    - ▶️ Transport is PLAYING (not stopped/paused)
    - 🔊 Actual audio is playing on the master/main track (not silence)
  - Check firewall settings (LinkAudio uses UDP for audio packets)
  - Try restarting both the sending device and the client

#### Step 5: Check Buffer Status
- Press 's' to show status
- Look at "=== Audio Buffer Status ==="
- "Buffer usage" should be > 0% when audio is being received
- If always 0%, audio is not being received from the network

#### Quick Diagnostic Command Sequence
```bash
# Start client
./build/bin/link_audio_client --buffer-size 1024

# Then:
s  # Show status - check peers, channels, subscription
   # Press Space to start playback
   # Wait 5 seconds for debug output
s  # Show status again - check buffer usage
```

### Wrong audio device selected
- Use `--list-devices` to see all available devices and their indices
- Use `-i <index>` and `-o <index>` command-line options
- Or press 'i' or 'o' during runtime to change devices
- Note: On macOS, device indices may change when devices are connected/disconnected

## Architecture

```
┌─────────────────────────────────────────────────────────┐
│                   Link Audio Client                      │
├─────────────────────────────────────────────────────────┤
│                                                          │
│  Input Device  ──► [Input Callback] ──► Audio Buffer   │
│       │                    │                    │        │
│       │                    ▼                    │        │
│       │           [Link Session State]          │        │
│       │                    │                    │        │
│       │                    ▼                    ▼        │
│       │              Beat Time Sync    Network Stream   │
│       │                    │                    │        │
│       │                    ▼                    │        │
│       │           [Output Callback] ◄───────────┘        │
│       │                    │                             │
│       └────────────────────┼─────────────────────────────┘
│                            ▼
│                     Output Device
└─────────────────────────────────────────────────────────┘
                            │
                            ▼
                   [Network - Link Session]
                            │
        ┌───────────────────┼───────────────────┐
        ▼                   ▼                   ▼
   Other Link         Ableton Live        Other Link
    Devices             (DAW)               Apps
```

## API Reference

### Key Functions

- `initializeAudio()`: Sets up PortAudio input/output streams
- `initializeLink()`: Creates and configures Link session
- `audioInputCallback()`: Processes incoming audio frames
- `audioOutputCallback()`: Generates outgoing audio frames
- `tempoCallback()`: Handles tempo changes from Link
- `startStopStateCallback()`: Handles playback state changes

## License

This project uses:
- [Ableton Link](https://github.com/Ableton/link) - GPL v2+ with additional permissions
- [PortAudio](http://www.portaudio.com/) - MIT License

## Contributing

Feel free to submit issues and enhancement requests!

## References

- [Ableton Link Documentation](https://ableton.github.io/link/)
- [PortAudio Documentation](http://www.portaudio.com/docs/v19-doxydocs/)
- [Link Protocol Specification](https://github.com/Ableton/link/blob/master/LINK-PROTOCOL.md)
