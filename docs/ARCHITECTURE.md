# ANCS Mirror: Architecture & Workflow

## The Core Workflow

The process from your PC booting up to a notification appearing on your screen involves three main phases:

### 1. The Advertisement & Pairing Phase (Setup)
Because iOS considers notifications highly sensitive, it won't just offer them to any paired Bluetooth device.
*   **The Advertisement:** When your Linux PC wants to receive notifications, it must act as a BLE Peripheral. It broadcasts a "Service Solicitation" containing the ANCS UUID (`7905f431...`). This is essentially the PC shouting, *"I am a device capable of displaying Apple Notifications!"*
*   **The Pairing:** When you open your iPhone's Bluetooth settings, it sees this specific advertisement. When you pair, the iPhone notes that this PC requested ANCS access, which is what makes the **"Share System Notifications"** toggle appear in iOS settings.

### 2. The Connection & Subscription Phase (Initialization)
Once paired and authorized, our C++ application takes over as a BLE Central/Client.
*   **Connection:** `SimpleBLE` connects to the iPhone using its MAC address.
*   **Discovery:** It asks the iPhone for a list of available services. It finds the ANCS Service.
*   **Subscription:** The PC subscribes to two crucial ANCS characteristics:
    *   **Notification Source:** A lightweight channel that just says "Hey, Event ID 0 (New Notification) arrived, and its unique ID is 12345".
    *   **Data Source:** A heavier channel used to receive the actual text/content of the notification.

### 3. The Data Retrieval Phase (The Loop)
When a message arrives (e.g., from Discord):
1.  **Alert:** The iPhone sends an 8-byte alert over the **Notification Source**. It says: "New Event! Category: Social, UID: 999".
2.  **Request:** Our C++ app receives this. It immediately writes a binary command to the iPhone's **Control Point** characteristic saying: "Give me the AppIdentifier, Title, and Message for UID 999."
3.  **Response:** The iPhone streams the requested data back over the **Data Source**. Because Bluetooth packets are small, this data arrives in chunks.
4.  **Parsing & Display:** Our C++ app buffers the chunks, parses the binary structure according to Apple's spec, maps the `AppIdentifier` (e.g., `com.hammerandchisel.discord`) to a Linux icon, and hands it off to `libnotify` via D-Bus to draw the UI.

---

## Distribution Strategy

To turn this C++ code and Python advertisement script into a "real app" that users can easily install, we need to package it so it integrates seamlessly with the Linux desktop.

### 1. System Integration (systemd)
The application needs to run automatically in the background without a terminal. We do this using `systemd` user services.

We would create a `ancs-mirror.service` file:
```ini
[Unit]
Description=ANCS Notification Mirroring
After=bluetooth.target

[Service]
ExecStart=/usr/bin/ancs-mirror
Restart=on-failure

[Install]
WantedBy=default.target
```

### 2. Combining the Advertiser and the Client
Right now, we have a Python script handling the advertisement (so the toggle appears) and a C++ app handling the actual data. 
*   **For production:** We would rewrite the D-Bus advertisement logic (currently in Python) directly in C++ using `sdbus-c++` or `libdbus`. This way, a single executable (`ancs_mirror`) handles both making the PC discoverable *and* processing the incoming notifications.

### 3. Packaging Formats
Once it's a single binary, you distribute it using standard Linux packaging:

*   **Flatpak (Recommended):** This is the most modern approach. You create a Flatpak manifest (`org.ancs.Mirror.json`). It bundles `SimpleBLE` and ensures it works across Fedora, Ubuntu, Arch, etc. You would publish it to Flathub.
*   **Debian/APT (`.deb`):** You create a Debian package. When the user types `sudo apt install ancs-mirror.deb`, it places the binary in `/usr/bin/` and the systemd service in `/usr/lib/systemd/user/`.
*   **AppImage:** Similar to Flatpak, creating a standalone, run-anywhere file.

### 4. A GUI Frontend (Optional but ideal)
While the daemon runs in the background, a complete "App" usually has a settings window. You would build a small UI using Qt/GTK (or Electron/Tauri if you prefer web tech) that allows the user to:
*   See paired iPhones.
*   Toggle connection on/off.
*   Customize icon mappings.
