# Power Monitoring ESP32C3

An IoT power monitoring system built for the Seeed XIAO ESP32-C3 that monitors AC power state and reports status changes via MQTT protocol.

## Features

- **Real-time Power Monitoring**: Monitors AC power state through a digital input pin
- **MQTT Integration**: Publishes power state changes to an MQTT broker
- **WiFi Management**:
  - Stores WiFi credentials in SPIFFS for persistence
  - Remote WiFi configuration via MQTT
  - Automatic reconnection on WiFi loss
- **Over-The-Air (OTA) Updates**: Supports remote firmware updates via MQTT commands
- **State Change Detection**: Intelligently detects and reports power state transitions (ON/OFF)
- **Debouncing**: Uses a 10-sample window to filter out noise and ensure accurate state detection
- **NTP Time Sync**: Synchronizes time with NTP servers for accurate timestamps

## Hardware Requirements

- **Microcontroller**: Seeed XIAO ESP32-C3
- **Input**: Digital input on GPIO 10 (with internal pull-up enabled)
- **Power Supply**: Standard USB-C power supply

## Software Requirements

- [PlatformIO](https://platformio.org/)
- Arduino Framework for ESP32

## Dependencies

The following libraries are automatically installed by PlatformIO:

- `PubSubClient` - MQTT client library
- `ArduinoJson` (v6.21.3+) - JSON serialization/deserialization

## Installation

1. Clone this repository:
   ```bash
   git clone <repository-url>
   cd Bizsmart-PowerMonitoring-ESP32C3-master
   ```

2. Open the project in PlatformIO (VS Code with PlatformIO extension)

3. Update the default WiFi credentials in [main.cpp:11-12](src/main.cpp#L11-L12):
   ```cpp
   const char *ssid = "your-wifi-ssid";
   const char *password = "your-wifi-password";
   ```

4. Configure MQTT broker settings in [main.cpp:16-19](src/main.cpp#L16-L19):
   ```cpp
   const char *mqttServer = "your-mqtt-broker-ip";
   const int mqttPort = 1883;
   const char *mqttUser = "your-mqtt-username";
   const char *mqttPassword = "your-mqtt-password";
   ```

5. Build and upload:
   ```bash
   pio run --target upload
   ```

## Configuration

### GPIO Pin Configuration

- **GPIO 10**: Digital input for AC power monitoring (INPUT_PULLUP)

### MQTT Topics

- **Publish Topic**: `mqtt/AC_Monitoring`
- **Subscribe Topics**:
  - `mqtt/AC_Monitoring_SetWIFI` - For remote WiFi configuration
  - `mqtt/AC_Monitoring_OTA` - For OTA firmware updates

### Timing Configuration

Configure monitoring intervals in [main.cpp:22-23](src/main.cpp#L22-L23):

```cpp
int constantSendInterval = 20000;  // Regular status update interval (ms)
int checkACInterval = 5000;        // AC state check interval (ms)
```

### NTP Configuration

Time zone is set to GMT+8 (Singapore/Malaysia/Hong Kong). Modify in [main.cpp:157](src/main.cpp#L157):

```cpp
const long gmtOffset_sec = 28800;  // GMT+8
```

## MQTT Message Format

### Published Messages

**Regular Status Update:**
```json
{
  "command": "constant",
  "time": "2025-11-13 15:30:45",
  "MAC_id": "AA:BB:CC:DD:EE:FF",
  "state": "ON"
}
```

**State Change Event:**
```json
{
  "command": "state_change",
  "time": "2025-11-13 15:30:45",
  "MAC_id": "AA:BB:CC:DD:EE:FF",
  "state": "OFF"
}
```

**OTA Update Status:**
```json
{
  "command": "update",
  "time": "2025-11-13 15:30:45",
  "MAC_id": "AA:BB:CC:DD:EE:FF",
  "state": "SUCCESS"
}
```

### Subscribed Messages

**WiFi Configuration:**

Topic: `mqtt/AC_Monitoring_SetWIFI`
```json
{
  "ssid": "new-wifi-ssid",
  "pw": "new-wifi-password"
}
```

**OTA Update:**

Topic: `mqtt/AC_Monitoring_OTA`

Payload: `http://your-server.com/path/to/firmware.bin`

## How It Works

1. **Initialization**:
   - Reads WiFi credentials from SPIFFS (or uses defaults on first boot)
   - Connects to WiFi network
   - Synchronizes time with NTP server
   - Connects to MQTT broker and subscribes to configuration topics

2. **Monitoring Loop**:
   - Checks AC power state every 5 seconds via GPIO 10
   - Maintains a 10-sample history for debouncing
   - Requires 4 consistent readings to confirm state change
   - Publishes constant status updates every 20 seconds
   - Publishes immediate alert on state transitions

3. **State Detection Logic**:
   - Monitors digital input (HIGH = AC ON, LOW = AC OFF)
   - Uses sliding window of last 10 readings
   - Confirms state when 4+ consecutive samples match
   - Prevents false triggers from electrical noise

4. **Auto-Recovery**:
   - Reconnects to WiFi every 5 seconds if disconnected
   - Reconnects to MQTT every 5 seconds if disconnected
   - Preserves configuration in SPIFFS across reboots

## Remote Configuration

### Updating WiFi Credentials

Publish to `mqtt/AC_Monitoring_SetWIFI`:
```json
{
  "ssid": "new-network",
  "pw": "new-password"
}
```

The device will:
1. Attempt to connect with new credentials (20-second timeout)
2. Save credentials to SPIFFS if successful
3. Revert to previous credentials if connection fails

### Performing OTA Update

Publish firmware URL to `mqtt/AC_Monitoring_OTA`:
```
http://example.com/firmware.bin
```

The device will:
1. Download firmware from the specified URL
2. Validate content type and size
3. Flash new firmware
4. Publish update status via MQTT
5. Reboot automatically on success

## Troubleshooting

### Device Won't Connect to WiFi

1. Check serial monitor output at 9600 baud
2. Verify WiFi credentials
3. Ensure 2.4GHz WiFi is available (ESP32-C3 doesn't support 5GHz)

### MQTT Connection Issues

1. Verify MQTT broker is accessible
2. Check firewall settings on broker
3. Confirm MQTT credentials are correct
4. Check MQTT topic permissions

### False State Changes

1. Increase debouncing threshold (currently 4 out of 10 samples)
2. Adjust `checkACInterval` timing
3. Check for electrical noise on input pin

### OTA Update Fails

1. Ensure firmware binary is accessible via HTTP (port 80)
2. Content-Type must be `application/octet-stream`
3. Check sufficient free space for OTA partition
4. Verify binary is compiled for correct board

## File Structure

```
.
├── src/
│   └── main.cpp          # Main application code
├── include/              # Header files directory
├── lib/                  # Custom library directory
├── test/                 # Test files directory
├── platformio.ini        # PlatformIO configuration
└── README.md            # This file
```

## License

This project is part of the Bizsmart power monitoring system.

## Support

For issues and questions, please contact the development team or create an issue in the project repository.

## Security Notes

**WARNING**: This code contains hardcoded credentials. Before deploying to production:

1. Remove hardcoded WiFi and MQTT credentials from [main.cpp](src/main.cpp)
2. Use secure credential storage or provisioning methods
3. Enable MQTT authentication and TLS/SSL encryption
4. Implement secure OTA update mechanism with signature verification
5. Change default credentials immediately after first setup

## Version History

- **v1.0** - Initial release with core monitoring functionality
  - AC power state monitoring
  - MQTT integration
  - OTA update support
  - WiFi management via MQTT
