string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef suffix)
set(fixture "${WORK}/${suffix}")
set(manifest "${fixture}/project.ffproject")
set(package "${fixture}/Package")
file(MAKE_DIRECTORY "${fixture}")

function(run_game_app)
    execute_process(COMMAND ${ARGN} TIMEOUT 20 RESULT_VARIABLE status ERROR_VARIABLE message)
    if(NOT status STREQUAL "0")
        message(FATAL_ERROR "${ARGN} failed with ${status}: ${message}")
    endif()
endfunction()

run_game_app("${STUDIO}" --create-demo "${manifest}")
file(READ "${manifest}" project_json)
string(JSON customized SET "${project_json}" game [=[
{
    "display": {
        "renderWidth": 320, "renderHeight": 240, "windowWidth": 800, "windowHeight": 600,
        "aspectWidth": 4, "aspectHeight": 3, "scaling": "Integer",
        "pixelFilter": "Linear", "artFilter": "Nearest"
    },
    "tickRate": 120,
    "roundsToWin": 2,
    "roundSeconds": 10,
    "ui": {"menu": true, "hitEffects": true, "title": "Export test"}
}
]=])
file(WRITE "${manifest}" "${customized}\n")
run_game_app("${STUDIO}" --export-game "${manifest}" "${package}")
run_game_app("${package}/${RUNTIME_NAME}" --smoke-test)

# The exported executable must discover its sibling manifest regardless of the working directory.
file(WRITE "${package}/game.ffproject" "{ invalid }")
execute_process(COMMAND "${package}/${RUNTIME_NAME}" --smoke-test TIMEOUT 20
    RESULT_VARIABLE status ERROR_VARIABLE message)
if(NOT status STREQUAL "1" OR NOT message MATCHES "parse error")
    message(FATAL_ERROR "The exported executable did not read its bundled manifest: ${message}")
endif()

file(REAL_PATH "${fixture}" resolved_fixture)
file(REAL_PATH "${WORK}" resolved_work)
cmake_path(IS_PREFIX resolved_work "${resolved_fixture}" NORMALIZE contained)
if(contained AND NOT resolved_work STREQUAL resolved_fixture)
    file(REMOVE_RECURSE "${resolved_fixture}")
endif()
