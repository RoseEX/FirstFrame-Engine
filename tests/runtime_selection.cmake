get_filename_component(demo_directory "${DEMO}" DIRECTORY)
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${demo_directory}/assets" DESTINATION "${WORK}")
file(READ "${DEMO}" project_json)
string(JSON solo_project REMOVE "${project_json}" characterDefinitions 1)
set(manifest "${WORK}/solo.ffproject")
file(WRITE "${manifest}" "${solo_project}\n")

execute_process(COMMAND "${RUNTIME}" --smoke-test "${manifest}" TIMEOUT 20
    RESULT_VARIABLE status ERROR_VARIABLE message)
if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Default mirror match failed: ${message}")
endif()

execute_process(COMMAND "${RUNTIME}" --smoke-test "${manifest}" --p2 2 TIMEOUT 20
    RESULT_VARIABLE status ERROR_VARIABLE message)
if(status STREQUAL "0" OR NOT message MATCHES "Character or stage selection does not exist")
    message(FATAL_ERROR "Runtime accepted or misreported an invalid explicit selection: ${message}")
endif()
