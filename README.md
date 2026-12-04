# Soldank++
**Homepage:** https://www.soldankpp.app/

C++23 implementation of [OpenSoldat](https://github.com/opensoldat/opensoldat) game engine.

[![Discord](https://img.shields.io/discord/1224452056245600417.svg?label=Discord&logo=Discord&colorB=7289da&style=for-the-badge)](https://discord.gg/gvhsk8NZHD)

[Test Coverage Report](https://soldank-plus-plus.github.io/soldank-plus-plus/coverage/)
[Browser Client](https://soldank-plus-plus.github.io/soldank-plus-plus/browser-client/)

# Trailers
[![Soldank++ | Game Official Announcement Trailer](http://img.youtube.com/vi/nD0waXaUw5Y/0.jpg)](http://www.youtube.com/watch?v=nD0waXaUw5Y)

[![Soldank++ | Game Official Teaser Trailer](http://img.youtube.com/vi/Oyx72xEmqaY/0.jpg)](http://www.youtube.com/watch?v=Oyx72xEmqaY)

(Click on the images to go to YouTube)

# Screenshot
![screenshot](https://www.dropbox.com/scl/fi/i9yp7clwdossl0j3p3myh/soldank-plus-plus.png?rlkey=oysbty3186yz3jc3mkj2fela9&raw=1)

## Host a server with Docker

On a host with Docker installed, start the Soldank++ server in the background:

```sh
docker run -d --name soldank-server --restart unless-stopped \
  -p 23073:23073/udp soldankpp/server:latest
```

In the game client, connect to your host's IP address on port `23073`. For
players outside your local network, allow inbound UDP traffic on that port and
forward it to the Docker host if it's behind a router.

Set `SOLDANK_PORT` to change the server's UDP listen port. Publish the same port
on the host so players can connect using the port advertised to the lobby.

```sh
docker run -d --name soldank-server --restart unless-stopped \
  -e SOLDANK_PORT=24000 -p 24000:24000/udp soldankpp/server:latest
```

Use `docker logs -f soldank-server` to view the logs and
`docker stop soldank-server` to stop the server. To use your own
`soldat.ini`, add this option before the image name in the run command:

```sh
--mount "type=bind,source=$(pwd)/soldat.ini,target=/opt/soldank/soldat.ini,readonly"
```

Use [the bundled server config](docker/server.ini) as a starting point.
The server reads `Port` from `soldat.ini` by default. To override it on the
command line, run `./server --port 24000` or `./server -p 24000`.
The Docker entrypoint passes `SOLDANK_PORT` as `--port` when you supply no
arguments after the image name.

### Override files with Docker Compose

Use read-only bind mounts under the service's `volumes` to replace files or
directories under `/opt/soldank`. Keep only the entries you need in your
`compose.yml`.

```yaml
services:
  soldank:
    image: soldankpp/server:latest
    restart: unless-stopped
    ports:
      - "23073:23073/udp"
    volumes:
      - type: bind
        source: ./lobby_servers.txt
        target: /opt/soldank/lobby_servers.txt
        read_only: true
        bind:
          create_host_path: false
      - type: bind
        source: ./maps
        target: /opt/soldank/maps
        read_only: true
        bind:
          create_host_path: false
```

Create the host paths next to `compose.yml` and make them readable by the
container user (UID 10001), then run `docker compose up -d`.

Mounting the whole `maps` directory hides the bundled maps. Include
`ctf_Ash.pms` or set `Map` or `Map_Rotation` under `[GAME]` in a mounted
`soldat.ini` to use your own maps. To keep the bundled maps and add or replace
just one, mount the individual `.pms` file under `/opt/soldank/maps/`.
To replace all assets, mount each asset directory or root-level asset file you
want to replace. A mount over `/opt/soldank` would also hide the server binary
and entrypoint. [Docker bind mount documentation](https://docs.docker.com/engine/storage/bind-mounts/)

## Requirements
The project uses some of the features from C++23 standard, such as: ranges::contains or std::format.
Therefore, the minimum versions of the main compilers are:
- G++ 13
- Clang 15
- Visual Studio 2022 17.6.5

The project is written in C++23 and depends directly on:
- [OpenGL 2.1+](https://www.opengl.org/)
- [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake)
- [glad](https://glad.dav1d.de/)
- [glfw-3.3.8+](https://www.glfw.org/)
- [glm](https://github.com/g-truc/glm)
- [stb](https://github.com/nothings/stb)
- [FreeType](https://freetype.org/)
- [gtest 1.13.0+](https://github.com/google/googletest)
- [GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets)
- [daScript 0.4](https://dascript.org/)
- [cxxopts](https://github.com/jarro2783/cxxopts)
- [spdlog](https://github.com/gabime/spdlog)
- [simpleini](https://github.com/brofield/simpleini)
- [Dear ImGui](https://github.com/ocornut/imgui)
- [GoogleTest](https://github.com/google/googletest)
- [cpp-httplib](https://github.com/yhirose/cpp-httplib)
- [nlohmann/json](https://json.nlohmann.me/)

And indirectly (some of the above packages use those) on:
- [Protobuf](https://github.com/protocolbuffers/protobuf)
- [ZLIB](https://github.com/madler/zlib)
- [libpng](https://github.com/pnggroup/libpng)
- [BZip2](https://sourceware.org/bzip2/)

## Installing game assets

Download `soldankpp-assets.zip` from the [spp-assets v0.2 release](https://github.com/soldank-plus-plus/spp-assets/releases/tag/v0.2).
A fresh desktop build puts `client`, `server`, and the bundled Liberation Sans chat fonts in the output directory. Extract the ZIP there to add the game assets, including `play-regular.ttf`, then launch from that directory.

## Building
Recommended to build using [vcpkg](https://github.com/microsoft/vcpkg) to prepare
the package [GameNetworkingSockets](https://github.com/ValveSoftware/GameNetworkingSockets)
which unfortunately can't be prepared using [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake)

### Linux
In project root directory run:
```
git clone https://github.com/microsoft/vcpkg
./vcpkg/bootstrap-vcpkg.sh
```

Make sure you have CMake, Ninja and mold installed. The project uses [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) to download required packages.
To build the project, it's recommended to build it using presets:
```
cmake --preset clang-ninja-release-all
cmake --build --preset clang-ninja-release-all
```

compile_commands.json for LSP completion is generated by default in all CMakePresets.

### Windows
In project root directory run:
```
git clone https://github.com/microsoft/vcpkg
.\vcpkg\bootstrap-vcpkg.bat
```

Make sure you have CMake, Ninja and LLVM lld installed. The project uses [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake) to download required packages.
To build the project, it's recommended to build it using presets:
```
cmake --preset msvc-ninja-release-all
cmake --build --preset msvc-ninja-release-all
```
