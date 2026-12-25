# Narrow, fail-closed diagnostic hooks for the pinned JUCE source. These hooks
# never change call order, return handling, thread affinity or assertions.
function(opendaw_patch_preflight source)
    set(path "${source}/modules/juce_audio_processors_headless/format_types/juce_VST3PluginFormatImpl.h")
    file(READ "${path}" content)
    macro(replace_checked before after)
        string(FIND "${content}" "${before}" found)
        if(found LESS 0)
            message(FATAL_ERROR "Pinned JUCE preflight diagnostic anchor changed: ${before}")
        endif()
        string(REPLACE "${before}" "${after}" content "${content}")
    endmacro()
    if(NOT content MATCHES "OPENDAW native lifecycle diagnostics v1")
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
    endif()
    if(NOT content MATCHES "OPENDAW native lifecycle diagnostics v2")
        replace_checked([[            if (auto* exitFn = (ExitModuleFn) getFunction (exitFnName))
                exitFn();]]
            [[            if (auto* exitFn = (ExitModuleFn) getFunction (exitFnName))
            {
                // OPENDAW native lifecycle diagnostics v2
                opendawVst3DiagnosticPhase ("MODULE_EXIT_BEGIN");
                const auto exited = exitFn();
                opendawVst3DiagnosticPhase (exited ? "MODULE_EXIT_OK" : "MODULE_EXIT_FAILED");
            }]])
        replace_checked([[           #if JUCE_WINDOWS || JUCE_LINUX || JUCE_BSD
            library.close();
           #endif]]
            [[           #if JUCE_WINDOWS || JUCE_LINUX || JUCE_BSD
            opendawVst3DiagnosticPhase ("MODULE_UNLOAD_BEGIN");
            library.close();
            opendawVst3DiagnosticPhase ("MODULE_UNLOAD_OK");
           #endif]])
        replace_checked([[        if (isComponentInitialised)
        {
            component->terminate();
            isComponentInitialised = false;]]
            [[        if (isComponentInitialised)
        {
            opendawVst3DiagnosticPhase ("COMPONENT_TERMINATE_BEGIN");
            const auto terminated = component->terminate();
            opendawVst3DiagnosticPhase (terminated == kResultOk ? "COMPONENT_TERMINATE_OK" : "COMPONENT_TERMINATE_FAILED");
            isComponentInitialised = false;]])
        replace_checked([[            editControllerConnection->disconnect (componentConnection.get());
            componentConnection->disconnect (editControllerConnection.get());]]
            [[            opendawVst3DiagnosticPhase ("CONTROLLER_DISCONNECT_BEGIN");
            const auto controller = editControllerConnection->disconnect (componentConnection.get());
            opendawVst3DiagnosticPhase (controller == kResultOk ? "CONTROLLER_DISCONNECT_OK" : "CONTROLLER_DISCONNECT_FAILED");
            opendawVst3DiagnosticPhase ("COMPONENT_DISCONNECT_BEGIN");
            const auto component = componentConnection->disconnect (editControllerConnection.get());
            opendawVst3DiagnosticPhase (component == kResultOk ? "COMPONENT_DISCONNECT_OK" : "COMPONENT_DISCONNECT_FAILED");]])
        replace_checked([[        if (isControllerInitialised && ! holder->isIComponentAlsoIEditController())
            editController->terminate();]]
            [[        if (isControllerInitialised && ! holder->isIComponentAlsoIEditController())
        {
            opendawVst3DiagnosticPhase ("CONTROLLER_TERMINATE_BEGIN");
            const auto terminated = editController->terminate();
            opendawVst3DiagnosticPhase (terminated == kResultOk ? "CONTROLLER_TERMINATE_OK" : "CONTROLLER_TERMINATE_FAILED");
        }]])
        replace_checked([[            warnOnFailure (componentConnection->connect (editControllerConnection.get()));
            warnOnFailure (editControllerConnection->connect (componentConnection.get()));]]
            [[            opendawVst3DiagnosticPhase ("COMPONENT_CONNECT_BEGIN");
            const auto component = warnOnFailure (componentConnection->connect (editControllerConnection.get()));
            opendawVst3DiagnosticPhase (component == kResultOk ? "COMPONENT_CONNECT_OK" : "COMPONENT_CONNECT_FAILED");
            opendawVst3DiagnosticPhase ("CONTROLLER_CONNECT_BEGIN");
            const auto controller = warnOnFailure (editControllerConnection->connect (componentConnection.get()));
            opendawVst3DiagnosticPhase (controller == kResultOk ? "CONTROLLER_CONNECT_OK" : "CONTROLLER_CONNECT_FAILED");]])
        replace_checked([[        warnOnFailure (processor->setupProcessing (setup));

        holder->initialise();]]
            [[        opendawVst3DiagnosticPhase ("SETUP_PROCESSING_BEGIN");
        const auto setupResult = warnOnFailure (processor->setupProcessing (setup));
        opendawVst3DiagnosticPhase (setupResult == kResultOk ? "SETUP_PROCESSING_OK" : "SETUP_PROCESSING_FAILED");

        holder->initialise();]])
        replace_checked([[        for (int i = 0; i < numInputBuses; ++i)
            warnOnFailure (holder->component->activateBus]]
            [[        opendawVst3DiagnosticPhase ("AUDIO_BUS_ACTIVATION_BEGIN");
        for (int i = 0; i < numInputBuses; ++i)
            warnOnFailure (holder->component->activateBus]])
        replace_checked([[        warnOnFailure (holder->component->setActive (true));
        warnOnFailureIfImplemented (processor->setProcessing (true));

        isActive = true;]]
            [[        opendawVst3DiagnosticPhase ("SET_ACTIVE_BEGIN");
        const auto activated = warnOnFailure (holder->component->setActive (true));
        opendawVst3DiagnosticPhase (activated == kResultOk ? "SET_ACTIVE_OK" : "SET_ACTIVE_FAILED");
        opendawVst3DiagnosticPhase ("SET_PROCESSING_BEGIN");
        const auto processing = warnOnFailureIfImplemented (processor->setProcessing (true));
        opendawVst3DiagnosticPhase (processing == kResultOk ? "SET_PROCESSING_OK" :
                                    processing == kNotImplemented ? "SET_PROCESSING_NOT_IMPLEMENTED" : "SET_PROCESSING_FAILED");

        isActive = true;]])
    endif()
    file(WRITE "${path}" "${content}")
endfunction()
