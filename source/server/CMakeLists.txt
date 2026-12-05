set(soldank_server_scripting_modules
    scripting/IScriptingEngine.cpp
    scripting/dascript/DaScriptScriptingEngine.cpp
)

set(server_lib_modules
    chat/ChatService.cpp
    networking/event_handlers/ChatSendRequestNetworkEventHandler.cpp
    application/Application.cpp
    application/LaunchParameters.cpp
    application/ServerBootstrap.cpp
    application/ServerConfig.cpp
    application/ServerConfigLoader.cpp
    application/ServerState.cpp

    runtime/ServerCommandQueues.cpp
    runtime/ServerRuntime.cpp
    runtime/ServerRuntimeServices.cpp
    runtime/ServerSimulationEventRouter.cpp

    sessions/PlayerSessionManager.cpp

    events/ServerEvent.cpp

    replication/ReplicationService.cpp

    networking/IGameServer.cpp
    networking/ServerNetworkHost.cpp
    networking/GameServer.cpp
    networking/CoreEventsConnectionNotifier.cpp
    networking/LobbyClient.cpp
    networking/event_handlers/KillCommandNetworkEventHandler.cpp
    networking/event_handlers/EmoteRequestNetworkEventHandler.cpp
    networking/event_handlers/TeamSwitchRequestNetworkEventHandler.cpp
    networking/event_handlers/PingCheckNetworkEventHandler.cpp
    networking/event_handlers/SoldierInputNetworkEventHandler.cpp
    networking/interface/NetworkingInterface.cpp
    networking/transport/TransportTypes.cpp
    networking/transport/IServerTransport.cpp
    networking/transport/GnsServerTransport.cpp
    networking/poll_groups/IPollGroup.cpp
    networking/poll_groups/PollGroupBase.cpp
    networking/poll_groups/EntryPollGroup.cpp
    networking/poll_groups/PlayerPollGroup.cpp
    networking/types/Connection.cpp
)

if (BUILD_WEBRTC_SERVER_TRANSPORT)
    list(APPEND server_lib_modules
        networking/transport/WebRtcServerTransport.cpp
    )
endif()

add_library(soldank_server_scripting)
target_sources(soldank_server_scripting
    PUBLIC
        FILE_SET all_soldank_server_scripting_modules TYPE CXX_MODULES FILES
        ${soldank_server_scripting_modules}
)

target_compile_definitions(soldank_server_scripting PRIVATE ${SERVER_COMPILE_DEFINITIONS})

if(MSVC)
  target_compile_options(soldank_server_scripting PRIVATE /W4)
else()
  if (BUILD_COMPILE_WITH_COVERAGE)
    target_compile_options(soldank_server_scripting PRIVATE -Wall -Wextra -Wpedantic -coverage -fprofile-arcs -ftest-coverage)
    target_link_options(soldank_server_scripting PRIVATE -coverage -fprofile-arcs)
  else()
    target_compile_options(soldank_server_scripting PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

target_include_directories(soldank_server_scripting PRIVATE ${CMAKE_SOURCE_DIR}/source/server)
target_link_libraries(soldank_server_scripting PRIVATE Glm)
target_link_libraries(soldank_server_scripting PRIVATE DaScript)
target_link_libraries(soldank_server_scripting PRIVATE Spdlog)
soldank_target_precompile_headers(soldank_server_scripting)

add_library(server_lib)
target_sources(server_lib
    PUBLIC
        FILE_SET all_my_modules TYPE CXX_MODULES FILES 
        ${server_lib_modules}
)

target_compile_definitions(server_lib PRIVATE ${SERVER_COMPILE_DEFINITIONS})
if (BUILD_WEBRTC_SERVER_TRANSPORT)
    target_compile_definitions(server_lib PRIVATE SOLDANK_ENABLE_WEBRTC_SERVER_TRANSPORT)
endif()

if(MSVC)
  target_compile_options(server_lib PRIVATE /W4)
else()
  if (BUILD_COMPILE_WITH_COVERAGE)
    target_compile_options(server_lib PRIVATE -Wall -Wextra -Wpedantic -coverage -fprofile-arcs -ftest-coverage)
    target_link_options(server_lib PRIVATE -coverage -fprofile-arcs)
  else()
    target_compile_options(server_lib PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

target_include_directories(server_lib PRIVATE ${CMAKE_SOURCE_DIR}/source/server)

target_link_libraries(server_lib PRIVATE shared_lib)
target_link_libraries(server_lib PRIVATE GameNetworkingSockets2)
target_link_libraries(server_lib PRIVATE Spdlog)
target_link_libraries(server_lib PUBLIC soldank_server_scripting)
target_link_libraries(server_lib PRIVATE SimpleIni)
target_link_libraries(server_lib PRIVATE Httplib)
target_link_libraries(server_lib PRIVATE Threads::Threads)
if (BUILD_WEBRTC_SERVER_TRANSPORT)
    target_link_libraries(server_lib PRIVATE LibDataChannel::LibDataChannel)
endif()
soldank_target_precompile_headers(server_lib)

add_executable(server main.cpp)

target_compile_definitions(server PRIVATE ${SERVER_COMPILE_DEFINITIONS})

if(MSVC)
  target_compile_options(server PRIVATE /W4)
  set_target_properties(server PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
else()
  if (BUILD_COMPILE_WITH_COVERAGE)
    target_compile_options(server PRIVATE -Wall -Wextra -Wpedantic -coverage -fprofile-arcs -ftest-coverage)
    target_link_options(server PRIVATE -coverage -fprofile-arcs)
  else()
    target_compile_options(server PRIVATE -Wall -Wextra -Wpedantic)
  endif()
  set_target_properties(server PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/${CMAKE_BUILD_TYPE})
endif()

target_link_libraries(server PRIVATE shared_lib)
target_link_libraries(server PRIVATE server_lib)
target_link_libraries(server PRIVATE GameNetworkingSockets2)
target_link_libraries(server PRIVATE Spdlog)
target_link_libraries(server PRIVATE DaScript)
target_link_libraries(server PRIVATE Httplib)
target_link_libraries(server PRIVATE Threads::Threads)
if (BUILD_WEBRTC_SERVER_TRANSPORT)
    target_link_libraries(server PRIVATE LibDataChannel::LibDataChannel)
endif()

target_include_directories(server PRIVATE ${CMAKE_SOURCE_DIR}/source/server)
soldank_target_precompile_headers(server)

if (dascript_SOURCE_DIR AND EXISTS "${dascript_SOURCE_DIR}/daslib")
  add_custom_command(TARGET server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${dascript_SOURCE_DIR}/daslib"
      "${CMAKE_BINARY_DIR}/daslib"
    COMMENT "Copying daScript standard library to runtime root"
  )
endif()

install(TARGETS server DESTINATION ${CMAKE_SOURCE_DIR}/bin)
