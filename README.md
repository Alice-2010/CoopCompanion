# Alice Coop Companion

## Overview

Alice Coop Companion is a tool that allows players to play the 2010 PC game "Alice in Wonderland" by Étranges Libellules in a remote coop multiplayer mode.

## Supported Game Versions

- [x] Steam version
- [ ] North America (USA) DVDROM version
- [ ] French DVDROM version
- [ ] German/Austrian/Swiss DVDROM version
- [x] Polish DVDROM version
- [ ] Czech DVDROM version
- [ ] Russian DVDROM version
- [ ] Hungarian DVDROM version
- [ ] Brazilian DVDROM version

## Architecture Design

![architecture design](docs/design.png)

## Build Instructions

### Prerequisites

- Install [Go Compiler](https://go.dev/dl/) (1.26.5 or later).
    - Ensure `go.exe` is available in your `PATH` environment variable.
- Install [MSVC Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) or from [Visual Studio Installer](https://visualstudio.microsoft.com/downloads/) (select "Desktop development with C++" workload).
    - Ensure `cl.exe` (x86 build) is available in your `PATH` environment variable.
- Install [Make](http://gnuwin32.sourceforge.net/packages/make.htm).
    - Ensure `make.exe` is available in your `PATH` environment variable.

### Build Steps

> [!IMPORTANT]
> Ensure you are in a shell where the x86 build of `cl` command (MSVC compiler) is available.
>
> For this, you may be required to enter Visual Studio's `vcvars32.bat` script.

1. Clone the repository
   ```bash
   git clone https://github.com/Alice-2010/AliceCoopCompanion.git --recursive
   ```
2. Navigate to the project directory
   ```bash
   cd AliceCoopCompanion
   ```
3. Ensure you have the required dependencies installed
   ```bash
   go mod tidy
   ```
4. Build the project using Make
   ```bash
   make build
   ```
   - This will build the CoopCompanion server and the GameHook client.
      - If you would want to build a certain component, run `make -C "<component directory>" build`

## Installation Instructions

> [!IMPORTANT]
> Both players must have the same version of the game installed.
> 
> Any modifications to the game's EXE file will cause the server to falsely detect mismatching game versions and reject requests from your game client.
>
> It is also recommended to use the same version of the CoopCompanion DLL to avoid any compatibility issues.

- Download and install [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases/latest)
    - IMPORTANT: If you are on an HP OMEN computer, also follow the instructions in [this Github issue](https://github.com/nefarius/ViGEmBus/issues/99) to ensure ViGEmBus works correctly.
- Download the [latest release of CoopCompanion](https://github.com/Alice-2010/AliceCoopCompanion/releases/latest)
- Extract the contents of the release zip file.
- Move the `d3d9.dll` file into the root folder of your Alice in Wonderland game installation folder.
- Launch the game, and enter the address of the server where a `CoopCompanion` instance is running.
    - If you are running the server instance yourself, ensure that the server it is running on is reachable by all intended players. Check IP or ISP restrictions, port restrictions, and firewall settings.
- Click "Connect" to connect to the server.
- You should now be able to create (host) a new session, or join an existing session by entering the session ID.

### Assigning the Virtual Controller Slot

- Connect to the Server, and either Host a new session, or Join an existing session via it's session ID.
- Open the Control Setup menu (including the one when launching the game).
- Assign any input (keyboard or controller) to Player 1. Ensure nothing is assigned to Player 2.
- Press the `backspace` key on your keyboard.
- Confirm changes.
- Reopen the Control Setup menu using the input device assigned to Player 1.
    - Both players should now have an input device assigned.
    - If you are the Host, Player 2 should have a controller assigned.
    - If you Joined an existing session, Player 1 should have a controller assigned, and Player 2 will be assigned what you had originally assigned.
- Confirm changes again.

