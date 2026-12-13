# AddressSanitizer and UndefinedBehaviorSanitizer configuration

function(rdm_apply_sanitizers target_name)
    if(MSVC)
        if(RDM_ENABLE_ASAN)
            target_compile_options(${target_name} PRIVATE /fsanitize=address)
        endif()
        return()
    endif()

    set(_sanitizers "")
    if(RDM_ENABLE_ASAN)
        list(APPEND _sanitizers "address")
    endif()
    if(RDM_ENABLE_UBSAN)
        list(APPEND _sanitizers "undefined")
    endif()

    if(_sanitizers)
        list(JOIN _sanitizers "," _san_flags)
        target_compile_options(${target_name} PRIVATE
            -fsanitize=${_san_flags}
            -fno-omit-frame-pointer
            -fno-sanitize-recover=all
        )
        target_link_options(${target_name} PRIVATE
            -fsanitize=${_san_flags}
        )
    endif()
endfunction()
