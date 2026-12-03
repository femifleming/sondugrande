# CLAP builds through clap-juce-extensions (JUCE 9 has no CLAP format of its own), pinned as a
# submodule in third_party/clap-juce-extensions.
#
# Its wrapper only knows mono and stereo buses: for any wider bus it leaves the port type unset
# (a dangling pointer for the host), offers the host no other layouts and pairs ports of different
# widths for in-place processing. This module compiles a copy of the wrapper, patched at configure
# time, that
#   * names an Ambisonic bus as such (CLAP_PORT_AMBISONIC) and answers the clap.ambisonic
#     extension (ACN / SN3D), any other wide bus with no port type;
#   * offers, for a plug-in whose main output is Ambisonic by default, every order it takes from
#     that default down to 1st, then stereo, as audio-ports configs, so a host that cannot take 64
#     channels can pick a smaller one;
#   * pairs ports for in-place processing only when they are the same width;
#   * asks the host to rescan the parameter values after a state load.
# The submodule itself is left untouched. Every replacement must find its text, or configuring stops.
#
# usage: include(cmake/ClapAmbisonic.cmake) after add_subdirectory(JUCE), then
#        clap_juce_extensions_plugin(TARGET <target> CLAP_ID ... CLAP_FEATURES ...)

set(CJE_DIR "${CMAKE_CURRENT_LIST_DIR}/../third_party/clap-juce-extensions")
if(NOT EXISTS "${CJE_DIR}/CMakeLists.txt" OR NOT EXISTS "${CJE_DIR}/clap-libs/clap/include/clap/clap.h")
    message(FATAL_ERROR "clap-juce-extensions is missing: run  git submodule update --init --recursive")
endif()
add_subdirectory("${CJE_DIR}" "${CMAKE_BINARY_DIR}/clap-juce-extensions" EXCLUDE_FROM_ALL)

set(_cje_out "${CMAKE_BINARY_DIR}/clap-wrapper-ambisonic")
file(MAKE_DIRECTORY "${_cje_out}")
file(READ "${CJE_DIR}/src/wrapper/clap-juce-wrapper.cpp" _w)

macro(_cje_replace old new)
    string(FIND "${_w}" "${old}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "ClapAmbisonic.cmake: the clap-juce-extensions wrapper has changed, this text is gone:\n${old}")
    endif()
    string(REPLACE "${old}" "${new}" _w "${_w}")
endmacro()

# the port's current layout (the host may have picked another config), any width
_cje_replace([=[        const auto busDefaultLayout = bus->getDefaultLayout();

        // For now we only support mono or stereo buses
        jassert(busDefaultLayout == juce::AudioChannelSet::mono() ||
                busDefaultLayout == juce::AudioChannelSet::stereo());
]=] [=[        const auto busDefaultLayout = bus->getCurrentLayout();   // (patched: any width, the current config)
]=])

# in place only with a port of the same width
_cje_replace([=[        if (processor->getBus(!isInput, (int)index) != nullptr)
        {]=] [=[        if (auto *otherBus = processor->getBus(!isInput, (int)index);
            otherBus != nullptr && otherBus->getCurrentLayout().size() == busDefaultLayout.size())
        {]=])

# the port type of a wide bus
_cje_replace([=[        else
            jassertfalse; // @TODO: implement CLAP_PORT_SURROUND and CLAP_PORT_AMBISONIC through
                          // extensions
]=] [=[        else if (busDefaultLayout.getAmbisonicOrder() >= 0)
            info->port_type = CLAP_PORT_AMBISONIC;
        else
            info->port_type = nullptr;
]=])

# audio-ports configs (every Ambisonic order down from the default, then stereo) and clap.ambisonic
_cje_replace([=[    uint32_t audioPortsConfigCount() const noexcept override
    {
        DBG("audioPortsConfigCount CALLED - returning 0");
        return 0;
    }
    bool audioPortsGetConfig(uint32_t /*index*/,
                             clap_audio_ports_config * /*config*/) const noexcept override
    {
        return false;
    }
    bool audioPortsSetConfig(clap_id /*configId*/) noexcept override { return false; }
]=] [=[    // (patched) a plug-in whose main output is Ambisonic by default: every order it takes from
    // that default down, then stereo; the other buses at their defaults
    juce::Array<juce::AudioProcessor::BusesLayout> ambisonicConfigs() const
    {
        juce::Array<juce::AudioProcessor::BusesLayout> list;
        if (processor->getBusCount(false) < 1)
            return list;
        const int top = processor->getBus(false, 0)->getDefaultLayout().getAmbisonicOrder();
        if (top < 1)
            return list;
        juce::AudioProcessor::BusesLayout base;
        for (int i = 0; i < processor->getBusCount(true); ++i)
            base.inputBuses.add(processor->getBus(true, i)->getDefaultLayout());
        for (int i = 0; i < processor->getBusCount(false); ++i)
            base.outputBuses.add(processor->getBus(false, i)->getDefaultLayout());
        for (int o = top; o >= 0; --o)
        {
            auto l = base;
            l.outputBuses.getReference(0) =
                o > 0 ? juce::AudioChannelSet::ambisonic(o) : juce::AudioChannelSet::stereo();
            if (processor->checkBusesLayoutSupported(l))
                list.add(l);
        }
        return list;
    }
    static const char *portTypeOf(const juce::AudioChannelSet &s)
    {
        if (s == juce::AudioChannelSet::mono())
            return CLAP_PORT_MONO;
        if (s == juce::AudioChannelSet::stereo())
            return CLAP_PORT_STEREO;
        if (s.getAmbisonicOrder() >= 0)
            return CLAP_PORT_AMBISONIC;
        return nullptr;
    }
    bool implementsAudioPortsConfig() const noexcept override
    {
        return !ambisonicConfigs().isEmpty();
    }
    uint32_t audioPortsConfigCount() const noexcept override
    {
        return (uint32_t)ambisonicConfigs().size();
    }
    bool audioPortsGetConfig(uint32_t index,
                             clap_audio_ports_config *config) const noexcept override
    {
        const auto list = ambisonicConfigs();
        if (index >= (uint32_t)list.size())
            return false;
        const auto &l = list.getReference((int)index);
        const auto out = l.getMainOutputChannelSet();
        const int order = out.getAmbisonicOrder();
        static const char *const nth[] = {"", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th"};
        config->id = index;
        if (order > 0 && order <= 7)
            snprintf(config->name, sizeof(config->name), "%s order Ambisonics (%d channels)",
                     nth[order], out.size());
        else
            snprintf(config->name, sizeof(config->name), "Stereo");
        config->input_port_count = (uint32_t)l.inputBuses.size();
        config->output_port_count = (uint32_t)l.outputBuses.size();
        config->has_main_input = !l.inputBuses.isEmpty();
        config->main_input_channel_count =
            config->has_main_input ? (uint32_t)l.getMainInputChannelSet().size() : 0;
        config->main_input_port_type =
            config->has_main_input ? portTypeOf(l.getMainInputChannelSet()) : nullptr;
        config->has_main_output = true;
        config->main_output_channel_count = (uint32_t)out.size();
        config->main_output_port_type = portTypeOf(out);
        return true;
    }
    bool audioPortsSetConfig(clap_id configId) noexcept override
    {
        if (isActive())
            return false;
        const auto list = ambisonicConfigs();
        if (configId >= (clap_id)list.size())
            return false;
        return processor->setBusesLayout(list.getReference((int)configId));
    }

    using AmbisonicBase = clap::helpers::Plugin<
        clap::helpers::MisbehaviourHandler::CLAP_MISBEHAVIOUR_HANDLER_LEVEL,
        clap::helpers::CheckingLevel::CLAP_CHECKING_LEVEL>;
    static ClapJuceWrapper *ambisonicSelf(const clap_plugin_t *plugin)
    {
        return static_cast<ClapJuceWrapper *>(static_cast<AmbisonicBase *>(plugin->plugin_data));
    }
    static bool CLAP_ABI ambisonicIsConfigSupported(const clap_plugin_t *,
                                                    const clap_ambisonic_config_t *config)
    {
        return config != nullptr && config->ordering == CLAP_AMBISONIC_ORDERING_ACN &&
               config->normalization == CLAP_AMBISONIC_NORMALIZATION_SN3D;
    }
    static bool CLAP_ABI ambisonicGetConfig(const clap_plugin_t *plugin, bool isInput,
                                            uint32_t portIndex, clap_ambisonic_config_t *config)
    {
        auto *self = ambisonicSelf(plugin);
        auto *bus = self->processor->getBus(isInput, (int)portIndex);
        if (bus == nullptr || config == nullptr || bus->getCurrentLayout().getAmbisonicOrder() < 0)
            return false;
        config->ordering = CLAP_AMBISONIC_ORDERING_ACN;
        config->normalization = CLAP_AMBISONIC_NORMALIZATION_SN3D;
        return true;
    }
    static inline const clap_plugin_ambisonic_t ambisonicExtension{&ambisonicIsConfigSupported,
                                                                    &ambisonicGetConfig};
    const void *extension(const char *id) noexcept override
    {
        if ((strcmp(id, CLAP_EXT_AMBISONIC) == 0 || strcmp(id, CLAP_EXT_AMBISONIC_COMPAT) == 0) &&
            processor->getBusCount(false) > 0 &&
            processor->getBus(false, 0)->getDefaultLayout().getAmbisonicOrder() >= 0)
            return &ambisonicExtension;
        return nullptr;
    }
]=])

# after a state load the values have changed: tell the host to read them again (clap-validator's
# state-reproducibility tests ask for this)
_cje_replace([=[        processor->setStateInformation(chunkMemory.getData(), (int)chunkMemory.getSize());
        chunkMemory.reset();
        return true;]=] [=[        processor->setStateInformation(chunkMemory.getData(), (int)chunkMemory.getSize());
        chunkMemory.reset();
        if (_host.canUseParams())   // (patched)
            _host.paramsRescan(CLAP_PARAM_RESCAN_VALUES);
        return true;]=])

file(WRITE "${_cje_out}/clap-juce-wrapper.cpp.new" "${_w}")
file(COPY_FILE "${_cje_out}/clap-juce-wrapper.cpp.new" "${_cje_out}/clap-juce-wrapper.cpp" ONLY_IF_DIFFERENT)
file(COPY_FILE "${CJE_DIR}/src/wrapper/clap-juce-mac.mm" "${_cje_out}/clap-juce-mac.mm" ONLY_IF_DIFFERENT)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CJE_DIR}/src/wrapper/clap-juce-wrapper.cpp")

if(APPLE)
    set_property(TARGET clap_juce_sources PROPERTY INTERFACE_SOURCES "${_cje_out}/clap-juce-mac.mm")
else()
    set_property(TARGET clap_juce_sources PROPERTY INTERFACE_SOURCES "${_cje_out}/clap-juce-wrapper.cpp")
endif()
