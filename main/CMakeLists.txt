file(GLOB_RECURSE SOURCE_FILES
    Source/*.c*
)

idf_component_register(
    SRCS ${SOURCE_FILES}
    # Library headers must be included directly,
    # because all regular dependencies get stripped by elf_loader's cmake script.
    # TactilityCpp is vendored at vendor/TactilityCpp (Apache-2.0) so the project
    # builds standalone without a TactilityApps checkout.
    INCLUDE_DIRS ../vendor/TactilityCpp/Include
    REQUIRES TactilitySDK esp_http_client
)
