# Exercise stdin/stdout, editor rendering, saving and disconnect in one real process.
string(RANDOM LENGTH 12 suffix)
set(project "${CMAKE_CURRENT_BINARY_DIR}/mcp-${suffix}.world")
set(input "${project}.requests")
file(WRITE "${input}" [=[
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"integration","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"engine_edit","arguments":{"edits":[{"op":"create","name":"From MCP","mesh":"Cube","color":[1,0,0]}]}}}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"engine_capture","arguments":{}}}
{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"engine_save","arguments":{}}}
{"jsonrpc":"2.0","id":5,"method":"ping"}
]=])
execute_process(COMMAND "${EDITOR}" --mcp-headless "${project}"
    INPUT_FILE "${input}" OUTPUT_VARIABLE output RESULT_VARIABLE result TIMEOUT 20)
file(REMOVE "${input}")
if(NOT result EQUAL 0 OR NOT EXISTS "${project}")
    message(FATAL_ERROR "Editor did not save the requested project or exit normally")
endif()
file(READ "${project}" saved)
file(REMOVE "${project}")
if(NOT saved MATCHES "From MCP")
    message(FATAL_ERROR "Missing model edit")
endif()
string(REPLACE "\n" ";" replies "${output}")
list(FILTER replies EXCLUDE REGEX "^$")
list(LENGTH replies count)
if(NOT count EQUAL 5)
    message(FATAL_ERROR "Unexpected stdout content or notification reply")
endif()
foreach(index RANGE 0 4)
    list(GET replies ${index} reply)
    string(JSON id GET "${reply}" id)
    math(EXPR expected "${index}+1")
    if(NOT id EQUAL expected)
        message(FATAL_ERROR "Out-of-order reply")
    endif()
    if(index GREATER 0 AND index LESS 4)
        string(JSON failed GET "${reply}" result isError)
        if(failed)
            message(FATAL_ERROR "Tool failed: ${reply}")
        endif()
    endif()
    if(index EQUAL 2)
        string(JSON data GET "${reply}" result content 0 data)
        if(NOT data MATCHES "^iVBORw0KGgo")
            message(FATAL_ERROR "Expected a PNG")
        endif()
    endif()
endforeach()
