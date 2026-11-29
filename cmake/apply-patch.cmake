# Applies PATCH to the current source tree once: skips it if it is already applied (FetchContent re-runs patch steps).
execute_process(COMMAND git apply --reverse --check ${PATCH} RESULT_VARIABLE already OUTPUT_QUIET ERROR_QUIET)
if(NOT already EQUAL 0)
	execute_process(COMMAND git apply ${PATCH} RESULT_VARIABLE rc)
	if(NOT rc EQUAL 0)
		message(FATAL_ERROR "could not apply ${PATCH}")
	endif()
endif()
