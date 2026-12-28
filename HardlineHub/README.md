# Hardline Hub

Hardline Hub is an optional Windows dashboard for a local BF-Portable and Thugbot installation. Opening the dashboard leaves the current match and services alone.

- **Play** starts the local backend and Server 1 as needed, then waits up to two minutes for RCON and game registration. Thugbot handles the saved profile and the game launch. If login fails, check the profile in **Thugbot**.
- **Launching** means the local BFUlauncher helper is running. **Game open** means a Hardline game process has appeared. Play stays disabled during launch to prevent duplicate joins. The monitor checks process names and paths without reading the join URL or login token.
- **Game focus** follows Play and Join. Hub waits up to 90 seconds for a visible Hardline window from this installation, then requests focus once. Opening Hub again cancels a pending request.
- **Next map** shows the next live rotation entry for Server 1. Pick a different map and mode from the dropdown if desired. Confirm to end the round and load your choice. Selecting a row alone does nothing. If the rotation has changed, select again. When offline, use **Thugbot** → **Rotation** → **Start on selected** to change the first entry for the next start.
- **Thugbot** groups the original launcher controls into Match, Bots, Profile and More. Click a server card to manage that server's rotation. Dashboard actions always target Server 1.
- **Login status** at the top opens Profile. Saved means Windows has a stored profile. Signed in means BF-Portable accepted it in this Hub session. Press Play or Sign in and save to authenticate. Neither the indicator nor the monitor stores the password.
- **3D map** runs the installed local viewer in the same window. It needs Node.js and the installed WebView2 runtime.
- **Show windows** restores dedicated service windows hidden by the Hub. **Hide windows** brings them back under dashboard control. Shared terminals and unrelated program windows are excluded.
- **Stop server** ends the current match. **Stop all** also requests backend shutdown if no other Hardline server is running. Closing the Hub (X or Alt+F4) ends Server 1 and stops the local recorder, chat and key helpers, emulator, redirector, Apache and MySQL. The Hub closes its map viewer and leaves the game client open. Another active local server keeps its shared services. Minimize the Hub to keep the match running.
- On a normal close, managed windows stay hidden during shutdown. MySQL receives a clean shutdown request only after verifying which process owns its listener. Check `shutdown.log` beside the executable for the latest result. A failed view or `--check` does not initiate shutdown.
- **Active bots** counts the live bot positions in the current snapshot. The player counter includes the entire server roster. Frame time and ticks come from the latest minute report. The build check compares the loaded server DLL to the installed launcher's DLL.

## Local installation

1. Set up Thugbot V0.5 and BF-Portable first. The default layout for this integration is shown below. Server 1 uses game port 25200.
2. Copy this repository's `HardlineHub` folder next to `ThugbotHardline-V0.5` in `_modfiles`. Build the executable inside the copied folder using the steps below.
3. Run `HardlineHub.exe` or create a desktop shortcut to it. The app icon is embedded in the executable.

```text
<game folder>/
  BF-Portable/
    Battlefield_BFH_Server/
  _modfiles/
    ThugbotHardline-V0.5/Thugbot-Launcher.ps1
    HardlineHub/HardlineHub.exe
```

The Rust supervisor checks process paths, tracks dedicated windows, reads Server 1 telemetry and sends status over a private pipe to the WPF view. Hub.ps1 and Hub.xaml wrap the installed launcher in its own WPF window. Changes to the launcher layout or folder name may require updating the adapter.

## Build and test

From this directory with the x64 MSVC Rust toolchain installed, run these commands in PowerShell.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Test-Shutdown.ps1
cargo test --locked
cargo clippy --locked --all-targets -- -D warnings
cargo build --locked --release
# Close the dashboard before replacing its executable.
Copy-Item -LiteralPath .\target\release\HardlineHub.exe -Destination .\HardlineHub.exe -Force
Start-Process .\HardlineHub.exe -ArgumentList '--check' -WindowStyle Hidden -Wait
Get-Content test-result.txt
```

The check renders local dashboard and settings previews, checks the saved profile can be read, loads the local 3D map, and tests the map switch using simulated replies. Previews can show the local username. The check does not request a game join or restart the server. Keep all PS1 and XAML files beside HardlineHub.exe.
