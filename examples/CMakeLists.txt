add_subdirectory(component-demo)

if (SST_JUCEGUI_TUNING_ON)
    add_subdirectory(tuning-holder-check)
    add_subdirectory(tuning-style-check)
    add_subdirectory(tuning-render-check)
endif ()
