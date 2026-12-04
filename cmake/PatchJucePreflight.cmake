# Narrow, fail-closed diagnostic hooks for the pinned JUCE source. These hooks
# never change call order, return handling, thread affinity or assertions.
function(opendaw_patch_preflight source)
    set(path "${source}/modules/juce_audio_processors_headless/format_types/juce_VST3PluginFormatImpl.h")
    file(READ "${path}" content)
    if(content MATCHES "OPENDAW native lifecycle diagnostics v1")
        return()
    endif()
    macro(replace_checked before after)
        string(FIND "${content}" "${before}" found)
        if(found LESS 0)
            message(FATAL_ERROR "Pinned JUCE preflight diagnostic anchor changed: ${before}")
        endif()
        string(REPLACE "${before}" "${after}" content "${content}")
    endmacro()
    replace_checked("                if (proc())"
        "                // OPENDAW native lifecycle diagnostics v1\n                opendawVst3DiagnosticPhase (\"MODULE_ENTRY_BEGIN\");\n                const auto entryOk = proc();\n                opendawVst3DiagnosticPhase (entryOk ? \"MODULE_ENTRY_OK\" : \"MODULE_ENTRY_FAILED\");\n                if (entryOk)")
    replace_checked("                if (proc (library.getNativeHandle()))"
        "                opendawVst3DiagnosticPhase (\"MODULE_ENTRY_BEGIN\");\n                const auto entryOk = proc (library.getNativeHandle());\n                opendawVst3DiagnosticPhase (entryOk ? \"MODULE_ENTRY_OK\" : \"MODULE_ENTRY_FAILED\");\n                if (entryOk)")
    replace_checked("                factory = VSTComSmartPtr (proc(), IncrementRef::no);"
        "            {\n                opendawVst3DiagnosticPhase (\"FACTORY_BEGIN\");\n                factory = VSTComSmartPtr (proc(), IncrementRef::no);\n                opendawVst3DiagnosticPhase (factory != nullptr ? \"FACTORY_OK\" : \"FACTORY_FAILED\");\n            }")
    replace_checked("        if (! component.loadFrom (factory.get(), info.cid) || component == nullptr)"
        "        opendawVst3DiagnosticPhase (\"COMPONENT_CREATE_BEGIN\");\n        const auto created = component.loadFrom (factory.get(), info.cid) && component != nullptr;\n        opendawVst3DiagnosticPhase (created ? \"COMPONENT_CREATE_OK\" : \"COMPONENT_CREATE_FAILED\");\n        if (! created)")
    replace_checked("        if (warnOnFailure (component->initialize (host->getFUnknown())) != kResultOk)"
        "        opendawVst3DiagnosticPhase (\"COMPONENT_INITIALIZE_BEGIN\");\n        const auto initialized = warnOnFailure (component->initialize (host->getFUnknown()));\n        opendawVst3DiagnosticPhase (initialized == kResultOk ? \"COMPONENT_INITIALIZE_OK\" : \"COMPONENT_INITIALIZE_FAILED\");\n        if (initialized != kResultOk)")
    replace_checked("        if (! (isControllerInitialised || holder->fetchController (editController)))"
        "        opendawVst3DiagnosticPhase (\"CONTROLLER_FETCH_BEGIN\");\n        const auto fetched = isControllerInitialised || holder->fetchController (editController);\n        opendawVst3DiagnosticPhase (fetched ? \"CONTROLLER_FETCH_OK\" : \"CONTROLLER_FETCH_FAILED\");\n        if (! fetched)")
    replace_checked("            editController->initialize (holder->host->getFUnknown());"
        "        {\n            opendawVst3DiagnosticPhase (\"CONTROLLER_INITIALIZE_BEGIN\");\n            const auto controllerResult = editController->initialize (holder->host->getFUnknown());\n            opendawVst3DiagnosticPhase (controllerResult == kResultOk ? \"CONTROLLER_INITIALIZE_OK\" : \"CONTROLLER_INITIALIZE_FAILED\");\n        }")
    replace_checked("        configureParameters();\n        setupIO();"
        "        opendawVst3DiagnosticPhase (\"PARAMETERS_INITIALIZE_BEGIN\");\n        configureParameters();\n        opendawVst3DiagnosticPhase (\"PARAMETERS_INITIALIZE_OK\");\n        opendawVst3DiagnosticPhase (\"IO_SETUP_BEGIN\");\n        setupIO();\n        opendawVst3DiagnosticPhase (\"IO_SETUP_OK\");")
    file(WRITE "${path}" "${content}")
endfunction()
