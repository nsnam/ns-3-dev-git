# ns-3: API and model change history

ns-3 is an evolving system and there will be API or behavioral changes from time to time. Users who try to use scripts or models across versions of ns-3 may encounter problems at compile time, run time, or may see the simulation output change.

We have adopted the development policy that we are going to try to ease the impact of these changes on users by documenting these changes in a single place (this file), and not by providing a temporary or permanent backward-compatibility software layer.

A related file is the [RELEASE_NOTES.md](RELEASE_NOTES.md) file in the top level directory. This file complements [RELEASE_NOTES.md](RELEASE_NOTES.md) by focusing on API and behavioral changes that users upgrading from one release to the next may encounter. [RELEASE_NOTES.md](RELEASE_NOTES.md) attempts to comprehensively list all of the changes that were made. There is generally some overlap in the information contained in [RELEASE_NOTES.md](RELEASE_NOTES.md) and this file.

The goal is that users who encounter a problem when trying to use older code with newer code should be able to consult this file to find guidance as to how to fix the problem. For instance, if a method name or signature has changed, it should be stated what the new replacement name is.

Note that users who upgrade the simulator across versions, or who work directly out of the development tree, may find that simulation output changes even when the compilation doesn't break, such as when a simulator default value is changed. Therefore, it is good practice for _anyone_ using code across multiple ns-3 releases to consult this file, as well as the [RELEASE_NOTES.md](RELEASE_NOTES.md), to understand what has changed over time.

This file is a best-effort approach to solving this issue; we will do our best but can guarantee that there will be things that fall through the cracks, unfortunately. If you, as a user, can suggest improvements to this file based on your experience, please contribute a patch or drop us a note on ns-developers mailing list.

## Changes from ns-3.49 to ns-3-dev

### New API

* (core) Logging output can now be restricted to a simulation time span and/or to a set of simulator contexts (node ids). The filters are configured with new global `NS_LOG` tokens (e.g., `NS_LOG="TimeSpan={1.2s,1.5s}:ContextId=0,[2-4],6:PacketSink"`) or programmatically via `LogSetTimeSpan()` and `LogSetContextFilter()`.
* (network) Added `Ipv4Address::IsDocumentation()` to recognize the three IPv4 documentation prefixes reserved by RFC 5737.
* (internet) Added `Ipv4AddressHelper::AddAllocated()` and `Ipv6AddressHelper::AddAllocated()`, which register a single address as allocated, replacing `Ipv[4,6]AddressGenerator::AddAllocated()`.
* (internet) Added `Ipv4AddressHelper::IsAddressAllocated()` and `Ipv6AddressHelper::IsAddressAllocated()`, which tell whether an address has been allocated by an address helper of the simulation, replacing `Ipv[4,6]AddressGenerator::IsAddressAllocated()`.
* (mesh) Added the `PreqReceived`, `PrepReceived` and `PerrReceived` trace sources to `dot11s::HwmpProtocol`, fired when a PREQ, PREP or PERR element is received from a neighbor, and `flame::FlameProtocol::GetRoutingTable()`.
* (sixlowpan) Added `SixLowPanAdaptiveFlooding`, a mesh-under forwarding policy that adapts the re-broadcast rate to the observed network activity using the Trickle algorithm (RFC 6206), with per-packet forwarding deadlines and redundancy-based discarding.
* (zigbee) Added support for `ZigbeeZdo::IeeeAddrRequest` which allows obtaining remote nodes network address (16 bit address) using their IEEE address (64 bit address) as a reference.
* (antenna) `PhasedArrayModel::InvalidateChannels()` is now public, so that a new channel model can generate the channels of antennas used by another channel model.
* (tcp) Added `TcpTxBuffer::GetRenoSacked()`, which returns the bytes presumed delivered on behalf of duplicate ACKs when SACK is disabled.
* (wifi) Added a new `PcapConfiguration` which can be set using new method **ConfigPcapOptions** of `WifiHelper`.
* (visualizer) Added `visualizer.enable_flow_monitor()` to plot FlowMonitor statistics; `PyViz::ConnectTrace()`, which connects one of the generic handlers `Tx`, `Rx` and `Drop` to a Config path; and `PyViz::RecordTx()`, `RecordRx()` and `RecordDrop()`.
* (visualizer) Added `visualizer.set_speed()` and `visualizer.skip_to()`, and the `PyVizSpeed` and `PyVizStartTime` global values (`--PyVizSpeed`, `--PyVizStartTime`), to set the initial playback speed and skip the start of a simulation.
* (visualizer) Plugins can add values to each node's snapshot with `add_node_info()` and hold the simulation with `add_step_guard()`.
* (wifi) Added `WIFI_STANDARD_80211bn` and initial UHR classes (`UhrPhy`, `UhrPpdu`, `UhrFrameExchangeManager`, `UhrConfiguration`, `UhrCapabilities`, `UhrOperation`).
* (wifi) Added a new `ScanningChannels` attribute to `WifiAssocManager` to select the PHY(s) to use for the next channel scanning and the scope of the scanning, i.e., which channel(s) to scan in which band(s).
* (propagation) `ThreeGppPropagationLossModel` gained the `GetO2iShadowingStd()` virtual method returning the shadow fading standard deviation of O2I links.
* (propagation) Added `ChannelCondition::GetO2iDistance2dIn()` and `ChannelCondition::SetO2iDistance2dIn()`, the indoor part of the 2D distance of an O2I link, and `ThreeGppChannelConditionModel::SetO2iSub6GhzDistance2dIn()`, which selects its distribution below 6 GHz.
* (propagation) Added `ChannelConditionModel::GetBsAndUt()`, which identifies the BS and the UT of a link by their net devices.

### Changes to existing API

* (csma-layout) The `CsmaStarHelper::AssignIpv6Addresses` function signature has changed and is now analogous to the one of `CsmaStarHelper::AssignIpv4Addresses`.
* (point-to-point-layout) The `AssignIpv6Addresses` function signatures has changed and is now analogous to the one of `AssignIpv4Addresses`.
* (internet) The `Ipv[4,6]AddressGenerator` classes are now deprecated in favor of `Ipv[4,6]AddressHelper`.
* (visualizer) `visualizer.start()` now opens a browser based visualizer. The GTK visualizer (`visualizer.core`), its plugins, and their `populate-node-menu`/`simulation-periodic-update` signals were removed. Hooks and plugins registered with `add_initialization_hook()` and `register_plugin()` now receive the web visualizer object, which provides `add_node_panel()`, `add_panel()`, `add_overlay()`, `add_periodic_update()`, `add_tooltip_info()` and `set_node_color()`/`set_node_label()`/`set_node_size()`/`set_node_icon()`.
* (visualizer) The `PyViz` constructor no longer connects to trace sources; the Python visualizer connects them, skipping types whose modules are not built. The device-specific `PyViz` trace handlers were replaced by the generic `Tx`, `Rx` and `Drop` handlers. The `to` and `from` members of the last-packet samples (`TxPacketSample`, `RxPacketSample`) are now an `Address` instead of a `std::variant` of MAC address types; they hold the address of the receiving device (or the transmitting device's broadcast address when several devices received the packet) and of the transmitting device, and are empty when unknown.
* (internet-apps) The `LeaseInfo` class in DHCPv6 has been moved from the `ns3` namespace to become a private inner class of `Dhcp6Server` (`Dhcp6Server::LeaseInfo`), as it is an internal data structure not used in any public interface.
* (lr-wpan) ``GetChunkSuccessRate()`` in lr-wpan-error-model changed for ``GetChunkSuccessRateOQPSK()`` and ``GetChunkSuccessRateBPSK`` to support additional bands.
* (mesh) `dot11s::IePreq::GetDestinationList()` is now a const method.
* (wifi) The `MonitorSnifferRx` and `MonitorSnifferTx` trace sources of the `WifiPhy` class have been deprecated in favor of a new `MonitorSniffer` trace source of the `WifiPhy` class. If the trace contains information about the signal and noise, it is equivalent to `MonitorSnifferRx`; otherwise it is equivalent to `MonitorSnifferTx`.
* (wifi) `WifiPhy::NotifyMonitorSniffRx` and `WifiPhy::NotifyMonitorSniffTx` take a `WifiPhy::SniffInfo` instead of separate channel frequency, TXVECTOR, signal and noise, and STA-ID arguments.
* (spectrum) Custom `MatrixBasedChannelModel` implementations used with `ThreeGppSpectrumPropagationLossModel` must now set the new member `MatrixBasedChannelModel::ChannelParams::m_frequency` to the carrier frequency, in Hz, of the channels they generate. `ThreeGppSpectrumPropagationLossModel` uses it to compute the Doppler shift and the phases of the cluster delays. If it is not set, the simulation aborts when asserts are enabled; otherwise, the channel silently has no Doppler shift and wrong cluster phases.
* (sixlowpan) `SixLowPanGhcEngine::MAX_BACKREF_LEN` was removed: the GHC compressor no longer limits the length of a backreference.
* (wifi) Remove the AmpduTag class, which has not been used for ages

### Changes to build system

* (build) Debug builds no longer force asserts and logs on, so `--disable-asserts` and `--disable-logs` now work with them. When directly configuring via CMake, manually enable asserts and logs as desired.
* (visualizer) PyViz no longer needs GTK+ 3, GooCanvas, PyGObject, pygraphviz or IPython; it only requires the Python bindings. GTK+ 3 is still used by `GtkConfigStore`.
* (visualizer) The visualizer library now links only against the core and network modules instead of internet, wifi, lr-wpan and point-to-point.

### Changed behavior

* (traffic-control) `TrafficControlHelper::SetRootQueueDisc()` no longer aborts when a root queue disc has already been set. It discards the previously configured queue disc tree, so that a helper can be reconfigured and reused. Devices on which the helper was already installed are not affected.
* (traffic-control) The flow queues of `FqCoDelQueueDisc` are no longer limited to its `MaxSize`. When a single flow exceeds the overall limit, `FqCoDelQueueDisc` now drops packets from the head of that flow, recorded as `FqCoDelQueueDisc::OVERLIMIT_DROP` drops after dequeue, instead of the flow queue dropping the arriving packet. Trace sinks connected to the flow queues no longer see these drops, and see the dropped packets as dequeued instead.
* (internet) IPv4 packets with a documentation source or destination address are dropped on reception before local delivery or forwarding, with `DROP_ROUTE_ERROR`. Local output is allowed and logs a warning, including output from raw sockets with an IPv4 header.
* (wifi) Monitor sniffer events for a transmitted frame (`MonitorSniffer` and the deprecated `MonitorSnifferTx`) are raised when the PPDU transmission completes. The PCAP record time and the radiotap TSFT of a transmitted frame are therefore the end of the PPDU.
* (visualizer) `visualizer.start()`, and `Simulator::Run()` under `VisualSimulatorImpl`, return when **Exit** is clicked on the page, after running the rest of the simulation without the visualizer, so the scenario's code after them runs; previously they only returned when the process was interrupted. The page is only reachable with the token in the URL that the visualizer prints and opens.
* (aodv) On nodes with more than one AODV interface, the per-interface sends, their jitter draws and the default source address of `LoopbackRoute()` now follow NetDevice index order instead of socket heap address, so results no longer depend on heap layout.
* (wifi) A successful RTS/CTS or MU-RTS/CTS exchange counts as the initial exchange of an EDCA TXOP. A failure of the following data transmission can therefore trigger PIFS recovery when the other recovery conditions are met.
* (wifi) With `KeepProtectedIfNotResponded` enabled by default, QoS stations retain protection for nonresponding peers when continuing a TXOP after PIFS recovery or backoff. Set it to `false` to restore the previous behavior. EMLSR clients that miss a response still lose protection in these cases.
* (wifi) Main PHY of an EMLSR client is not requested to switch to an auxiliary link if the aux PHY is not in IDLE state or it is receiving the PHY header of a PPDU
* (wifi) AP MLDs start the EMLSR transition delay based on whether the medium was idle after the failed frame and on the outcome of PIFS recovery
* (wifi) A PHY configured with a reduced maximum modulation class can detect higher-modulation PPDUs of its configured Wi-Fi standard and decode their supported header fields. At the first unsupported field, it reports `DETECTED_UNSUPPORTED_MODULATION` via `PhyRxPpduDrop` and via `PhyRxDrop` for an addressed PSDU. It also fires `PhyRxPayloadBegin` with zero payload duration and keeps CCA busy through the end of the PPDU. `WifiPhy::SetMaxModulationClassSupported()` caps the requested class at the maximum for the configured Wi-Fi standard.
* (tcp) When SACK is disabled, `TcpTxBuffer::GetSacked()` no longer includes the segments guessed from duplicate ACKs (they are reported by `TcpTxBuffer::GetRenoSacked()`), so `TcpRecoveryOps::EnterRecovery()` is passed zero SACKed bytes. Each duplicate ACK removes one segment size from the bytes in flight, as in RFC 5681, instead of the size of one of the segments sent; the bytes in flight therefore differ from previous releases for senders whose segments are smaller than the segment size.
* (propagation, spectrum) With the `InterUeSpatialConsistency` attribute of the channel condition model enabled, `ThreeGppChannelModel` draws the shadow fading entry of its large scale parameter vector from the shadow fading field of `ThreeGppPropagationLossModel`, so the delay and angular spreads are cross-correlated with the shadow fading applied to the link as in TR 38.901 Table 7.5-6; channel realizations change.
* (spectrum) `ThreeGppChannelModel` generates the fast fading of O2I links without a LOS ray, as TR 38.901 Table 7.5-6 has no K-factor for O2I; the LOS state of an O2I link still sets its path loss and ZSD parameters. Channel realizations of O2I links in LOS change.
* (spectrum) `ThreeGppChannelModel` now converts the RMa NLOS and O2I ZOD offset of TR 38.901 Table 7.5-9, given through arctangents, from radians to degrees; the offset was previously about 57 times too small, so RMa channel realizations change.
* (propagation, spectrum) With the `InterUeSpatialConsistency` attribute of the channel condition model enabled, the spatially consistent fields of UTs on different floors are independent, as required by TR 38.901: O2I links are assigned the floor of the UT height model (or of the building with `BuildingsChannelConditionModel`) through the new `ChannelConditionModel::GetSpatialConsistencyRegion` method, so realizations of indoor UTs above the ground floor change.
* (propagation) `ThreeGppPropagationLossModel` now draws the shadow fading of O2I links with the standard deviation of the O2I column of TR 38.901 Table 7.5-6 (7 dB for UMa and UMi, 8 dB for RMa), and that of outdoor UMa and UMi links below 6 GHz with the one of Table 7.4.1-1. Previously every UMa and UMi link below 6 GHz used the 7 dB that Table 7.4.3-3 defines for O2I links only, and O2I links above 6 GHz used the value of their outdoor LOS/NLOS state, so path loss realizations change. With the `InterUeSpatialConsistency` attribute disabled, the shadowing of O2I links is also correlated over the O2I correlation distance of Table 7.5-6 instead of that of their outdoor LOS/NLOS state, and a link whose O2I state changes draws a new realization.
* (propagation) The second evaluation of the shadowing of a link by `ThreeGppPropagationLossModel` is now correlated with the first one through the actual displacement of the link; the first evaluation used to store a zero distance vector, so the second one drew an almost independent realization. Results change for every link whose path loss is evaluated more than once.
* (propagation) `ThreeGppPropagationLossModel` redraws the O2I penetration loss of a link above 6 GHz when its building type changes with the same LOS state, so results change for simulations whose channel condition model updates O2I link conditions.
* (propagation) The O2I vehicular penetration loss that `ThreeGppPropagationLossModel` draws for a UT moving between 30 and 120 km/h is now applied again when the UT returns to that speed range, instead of staying at 0 dB after the UT moved slower or faster.
* (spectrum) Without a precoding matrix, the received PSD that `ThreeGppSpectrumPropagationLossModel` computes for a transmitter with several antenna ports is now the mean over the transmit ports of the power each port delivers, `sum |H|^2 / numTxPorts` per RB, instead of the power of the co-phased sum of the ports, `sum_rx |sum_tx H|^2 / numTxPorts`, which formed a fixed beam. Results change for multi-port transmitters whose signals carry no precoding matrix, such as control channels and reference signals.
* (spectrum) `ThreeGppChannelModel` offsets the ray ZODs of the V2V scenarios from their cluster ZOD with the cluster ZSD of 7 degrees of TR 37.885 Table 6.2.3-1, instead of the 3/8 10^(mu lgZSD) of TR 38.901, so V2V channel realizations change.
* (spectrum) With the `InterUeSpatialConsistency` attribute of the channel condition model enabled, the V2V scenarios of `ThreeGppChannelModel` correlate the LSPs of nearby terminals over the correlation distances of TR 37.885 Table 6.2.3-1 instead of the UMa ones of TR 38.901, so spatially consistent V2V channel realizations change.
* (propagation) The V2V propagation loss models draw the blocker and the vehicle blockage loss of a NLOSv link once and keep them across the evaluations of the link, so the path loss of NLOSv links changes.
* (spectrum) `ThreeGppChannelModel` now uses the S band parameters of TR 38.811 Tables 6.7.2-4a and 6.7.2-6a for the NLOS links of the `NTN-Urban` and `NTN-Suburban` scenarios below 13 GHz, including the cross-correlations of Table 6.7.2-4a for `NTN-Urban`. It used the Ka band tables, so channel realizations of these links change.
* (spectrum) The departure angle spreads (ASD and ZSD) of the satellite links of the NTN scenarios of `ThreeGppChannelModel` are now zero, as required by NOTE 8 of TR 38.811 Tables 6.7.2-1a to 6.7.2-8b. The mean of their logarithm was set to the smallest positive double instead of minus infinity, which made both spreads 1 degree.
* (spectrum) With the `InterUeSpatialConsistency` attribute of the channel condition model enabled, the LSPs of the `NTN-Rural` scenario of `ThreeGppChannelModel` are spatially correlated over the distances of TR 38.811 Tables 6.7.2-7a to 6.7.2-8b (the RMa ones of TR 38.901, with an NLOS SF distance of 120 m as in `ThreeGppNTNRuralPropagationLossModel`), instead of the UMa ones.
* (spectrum) `ThreeGppChannelModel` now scales the cluster azimuths of links with 15 clusters (the Indoor-Office LOS links) with the C_phi of 1.211 of TR 38.901 Table 7.5-2, instead of 1.221, so their azimuth spreads are about 1% larger.
* (spectrum) `ThreeGppChannelModel::WrapAngles` reflects an out-of-range inclination into [0, pi] keeping the azimuth, as in TR 38.901 Sec. 7.5 Step 7, instead of also rotating the azimuth by pi; ray azimuths of rays whose zenith angle crosses 0 or 180 degrees change.
* (propagation) `ThreeGppRmaPropagationLossModel` applies the low-loss building penetration loss of TR 38.901 Table 7.4.3-2 to O2I links below 6 GHz, as at higher frequencies, instead of the fixed 20 dB of Table 7.4.3-3, which is only defined for UMa and UMi. The mean loss decreases by about 8 dB at 700 MHz and 6 dB at 3.5 GHz.
* (propagation) `ThreeGppUmaPropagationLossModel` draws the effective environment height of the breakpoint distance (TR 38.901 Table 7.4.1-1, note 1) once per link, instead of at every evaluation, and uniformly over 12, 15, ..., hUT - 1.5 m; the highest values were selected less often. The path loss of UMa links with a UT at 13 m or higher changes, and no longer varies between the evaluations of a static link.
* (propagation) `ThreeGppV2vUrbanPropagationLossModel` and `ThreeGppV2vHighwayPropagationLossModel` no longer add the O2I car penetration loss of TR 38.901 to the vehicles moving between 30 and 120 km/h, as the antennas are mounted on the vehicles and TR 37.885 does not define this loss for V2V links. The path loss of a link between two such vehicles decreases by 18 dB on average.
* (spectrum) `ThreeGppChannelModel` adds the UT height term of TR 38.901 Table 7.5-8 to the mean ZSD of the UMi NLOS links, and of the O2I links whose outdoor part is NLOS, when the UT is above the 10 m BS; the higher end of the link was always taken as the BS, so the term was zero. The median ZSD increases by up to 33% for a UT at 22.5 m.
* (propagation) The RMa, UMa and UMi-Street Canyon channel condition models compute the LOS probability of an O2I link with the outdoor part of its 2D distance, as in TR 38.901 Table 7.4.2-1, instead of its whole 2D distance, so more O2I links are in LOS. The indoor part is drawn with the condition of the link and is also the one of its building penetration loss.
* (propagation) The NTN propagation loss models only add the ionospheric scintillation loss below 6 GHz to the links whose ground terminal is at a latitude of at most 20 degrees, north or south, as in TR 38.811 Sec. 6.6.6.1.4, instead of at any latitude. The path loss of the other links below 6 GHz decreases, e.g., by 2.2 dB at 2 GHz.
* (spectrum) The channel updates of `ThreeGppChannelModel` (TR 38.901 Sec. 7.6.3.2, Procedure A, with `UpdatePeriod` set) recompute the power of each cluster with its own shadowing after the removal of weak clusters, so the updated channel realizations change.
* (propagation, spectrum) `ThreeGppPropagationLossModel`, `ThreeGppUmaChannelConditionModel` and `ThreeGppChannelModel` take as the BS of a link the endpoint with a net device of one of the `SiteNetDeviceTypes` of the channel condition model (LTE eNBs and NR gNBs by default), whatever its height. Without such a device, or with one at both ends, the BS is the higher endpoint. The path loss of the UMi-Street Canyon links whose BS is not at 10 m changes, and no longer depends on the direction of the link. UMi-Street Canyon simulations with UTs above a BS that uses another net device must add its type to `SiteNetDeviceTypes`.
* (dsdv) On nodes with more than one DSDV interface, the per-interface update sends and the default source address of `LoopbackRoute()` now follow NetDevice index order instead of socket heap address, so results no longer depend on heap layout.
* (internet) On nodes with more than one RIP or RIPng interface, route requests and updates are now sent on the interfaces in interface index order instead of socket heap address order, and the socket used to answer a request on an interface with several addresses no longer depends on heap layout.
* (internet) RIP and RIPng now abort, in all build profiles, if they cannot bind a socket to an address of an interface. Previously this was only checked by an assert at initialization, and not checked when an interface came up.
* (olsr) On nodes with more than one OLSR interface, each OLSR packet is now sent on the interfaces in IPv4 interface index order instead of socket heap address order, so results no longer depend on heap layout.
* (sixlowpan) The GHC compressor now emits a minimum-size bytecode, so packets sent with the `GHC` compression type can be smaller than in ns-3.49.

## Changes from ns-3.48 to ns-3.49

### New API

* (applications) Added `FlentApplication` and `FlentHelper` to configure and run Flent network benchmarking tests (`ping`, `tcp_upload`, `tcp_download`, and `rrul`) and export `.flent` JSON results.
* (applications) Added the `EnableSeqTsEchoHeader` attribute to `UdpEchoClient` and `UdpEchoServer`, and the `RxWithSeqTsEchoHeader` trace source to `UdpEchoClient`, to support UDP RTT measurements using `SeqTsEchoHeader`.
* (antenna) `PhasedArrayModel` gained a `GetApertures()` virtual method returning the horizontal and vertical apertures of the array, overridden by `UniformPlanarArray` with the apertures of the panel in its own plane.
* (applications) Added the `Tos` attribute to `PacketSink`.
* (core) The `Time` class now declares an explicit `operator==` on MSVC builds (guarded by `NS_MSVC`), to work around an MSVC 18 (2026) STL issue that otherwise breaks compilation. It is semantically identical to the defaulted comparison and has no behavioral effect on any platform.
* (core) The new `NS_OBJECT_TEMPLATE_CLASS_WITH_NS_DEFINE`  macro enables the registration of template classes inside a namespace.
* (core) Added the `TimeSpan` class and its `TimeSpanValue` attribute value (`time-span.h`), representing a time interval defined by a begin and an end time.
* (core) Added `StructValue` (`struct.h`), allowing an attribute to be represented by a struct whose fields are described by `StructField` descriptors.
* (core) Added `Watchdog::IsExpired()` and `TrickleTimer::IsRunning()`, and `ParameterLogger` overloads to log lists, sets, maps and optional values.
* (csma) Added `CsmaNetDevice::NotifyLinkDown()`, called when the device is detached from its channel.
* (network) Centralization of ``PPP`` and ``IEEE802`` numbers. These are now contained in network model in ``iana-ppp-numbers.h`` and ``iana-ieee802-numbers.h`` respectively.
* (network) `NetDevice` gained a `GetPaddingThreshold()` virtual method with a default implementation (returning 0) suitable for almost all existing devices. Payloads below this length may be padded by the link, with the padding delivered to the receiver as data. `CsmaNetDevice` and `FdNetDevice` override it (46 octets for Ethernet framing), and `SixLowPanNetDevice` uses it as a floor for its `CompressionThreshold` attribute so that small packets are sent uncompressed on padding links.
* (network) Added a `DataRate(bits, Time)` constructor, and `Buffer::Iterator::Write(first, last)` and `Read(first, last)` overloads for ranges of `uint8_t`.
* (network) The address classes (`Ipv4Address`, `Ipv6Address`, `Mac8Address`, `Mac16Address`, `Mac48Address`, `Mac64Address`, `InetSocketAddress`, `Inet6SocketAddress`) gained an `ADDRESS_LENGTH` constant.
* (network) `SimpleNetDevice`, `LrWpanNetDevice`, `LteNetDevice`, `SixLowPanNetDevice`, `AlohaNoackNetDevice`, `UanNetDevice` and `WifiNetDevice` gained or now fire a `MacRxDrop` trace source for received frames that no protocol handler consumes.
* (propagation) `ChannelConditionModel` gained `InterUeSpatialConsistency` and `SiteNetDeviceTypes` attributes enabling inter-UE (drop-based) spatial consistency (3GPP TR 38.901 Sec. 7.6.3): the LOS/NLOS state, indoor state and building type of the 3GPP channel condition models, and the shadow fading and O2I penetration loss of `ThreeGppPropagationLossModel`, become spatially consistent. The attribute is the single switch of the feature, also consulted by `ThreeGppChannelModel`.
* (propagation) `ThreeGppPropagationLossModel` gained the `GetO2iDistance2dInMax()` and `GetO2iDistance2dInSub6GhzMax()` virtual methods returning the upper bound of the O2I 2D-in distance of each scenario.
* (propagation) Added `SpatialGaussianField`, a stateless, position-keyed spatially-correlated Gaussian random field used by `ThreeGppPropagationLossModel`, `ThreeGppChannelConditionModel` and `ThreeGppChannelModel` for the inter-UE spatial consistency.
* (propagation) Added `ThreeGppNTNPropagationLossModel`, the common base class of the 3GPP NTN propagation loss models, with the `IonosphericScintillationLossEnabled` and `TroposphericScintillationLossEnabled` attributes.
* (sixlowpan) Added `SixLowPanMeshUnderRouting`, an abstract base class for pluggable mesh-under forwarding policies, and `SixLowPanSimpleFlooding`, the default policy preserving the historical flooding behavior. A policy can be selected per device through the new `SixLowPanNetDevice` attribute `MeshUnderRouting` or with `SixLowPanHelper::SetMeshUnderRouting()`.
* (sixlowpan) Added the `SixLowPanNetDevice` attribute `ForwardMesh` (default true), controlling whether a node relays received mesh-under packets, and the drop reason `DROP_MESH_NOT_ENABLED`.
* (sixlowpan) The `CompressionType` attribute of `SixLowPanNetDevice` accepts the new value `GHC`, selecting RFC 7400 Generic Header Compression on top of IPHC.
* (spectrum) `ThreeGppChannelModel` extends the drop-based spatial consistency to the large-scale parameters and the cluster and ray specific fast-fading variables when the `InterUeSpatialConsistency` attribute of its channel condition model is enabled, and gained `LargeBandwidthArrayModeling`, `ChannelBandwidth` and `MaxRaysPerCluster` attributes implementing the large bandwidth and large antenna array modeling of 3GPP TR 38.901 Sec. 7.6.2.2.
* (spectrum) Added the `LosRayOnly` attribute to `ThreeGppChannelModel`, which suppresses the stochastic clusters and keeps only the LOS ray (K-factor of infinity).
* (wifi) Added a new `ForceDisassociation` attribute to `StaWifiMac` to force a non-AP STA to disassociate from the current AP, which can be optionally notified through a Disassociation frame.
* (wifi) Added new attributes to `AdhocWifiMac` to control beacon transmissions: **BeaconGeneration** and **BeaconInterval** with the same meaning as for `ApWifiMac`. **BeaconJitter** and **EnableBeaconJitter** randomize the time of the first TBTT. When beacon generation is enabled, `AdhocWifiMac` implements IEEE 802.11 distributed IBSS beaconing. It is also possible to control the access category to use for beacons via the **BeaconAc** attribute.
* (wifi) Added the `SkipScanningIfApInfoAvail` attribute to `WifiDefaultAssocManager` to reuse AP information gathered from previously received Beacon frames instead of starting a new scanning procedure.
* (zigbee) It is now possible to send ZDO commands. The inclusion of ZDO in the Zigbee stack is optional and can be removed via helper configuration.
* (zigbee) Added support for APS data transmission with the 64-bit extended destination address mode, using a new NWK address map.
* Added the `nlohmann/json` library to enable JSON parsing and serialization within ns-3.

### Changes to existing API

* (core) The deprecated struct TypeTraits and its header type-traits.h have been removed; use the STL header <type_traits> instead.
* (internet) the `Ipv4InterfaceAddress` functions related to the setup of a secondary address have been removed. This includes `SetPrimary`, `SetSecondary`, and `IsSecondary`. If users have a need for this feature in the future, please document the need by opening a Work Item on ns-3-dev tracker.
* (lte) The per-scheduler `GetRbgSize()` private helpers and their copies of the Type 0 RBG size table (3GPP TS 36.213, table 7.1.6.1-1) in the FF MAC schedulers, `LteEnbPhy`, `LteUePhy` and `LteFfrAlgorithm` have been replaced by a single free function, `GetLteRbgSize()`, declared in `lte-common.h`. `LteFfrAlgorithm::GetRbgSize()` is kept and delegates to it.
* (network) After the introduction of the `iana::` enumerations for L2 protocol numbers, the old ones (e.g., `Ipv4L3Protocol::PROT_NUMBER`) have been deprecated.
* (network) Centralized IANA numbers list in ``network/utils`` is now used instead of the constexpr ``PROT_NUMBER`` found in the definition of multiple protocols.
* (network) `Buffer::Serialize`, `ByteTagList::Serialize`, `NixVector::Serialize`, `PacketMetadata::Serialize`, `PacketTagList::Serialize` and `Packet::Serialize` functions return now the number of serialized bytes instead of just `1` for a successful serialization.
* (network) `Buffer::Deserialize`, `ByteTagList::Deserialize`, `PacketMetadata::Deserialize`, `PacketTagList::Deserialize` and `Packet::Deserialize` functions return now the number of deserialized bytes instead of just `1` for a successful deserialization.
* (network) Pcap helpers now use ``LinkType`` enum contained in the ``iana`` namespace (``iana-link-type-numbers.h``).
* (propagation) The TypeId parent of `AlwaysLosChannelConditionModel` and `NeverLosChannelConditionModel` is now `ChannelConditionModel` instead of `Object`, so they expose the attributes of the base class.
* (sixlowpan) The `SixLowPanNetDevice` attributes `MeshUnderJitter` and `MeshCacheLength` moved to the mesh-under forwarding policy: use `SixLowPanSimpleFlooding::MeshUnderJitter` and `SixLowPanMeshUnderRouting::MeshCacheLength`, reachable through the device's `MeshUnderRouting` attribute (e.g., `MeshUnderRouting/MeshUnderJitter` in a `Config` path). The old device attributes are deprecated and forward to the current policy.
* (spectrum) The `three-gpp-channel-consistency-example` example and its plotting script were renamed `three-gpp-spatiotemporal-channel-consistency-example`, to distinguish the temporal (Procedure A) consistency it demonstrates from the inter-UE spatial consistency of the new `three-gpp-inter-ue-spatial-consistency-example`.
* (spectrum) The `PhasedArraySpectrumPropagationLossModel::CalcRxPowerSpectralDensity()` now requires the beamforming vectors of the two phased arrays to be passed as parameters (pass the vectors in effect when the signal was transmitted and received, respectively); the variant that read them from the arrays was removed without deprecation.
* (spectrum) The private virtual `PhasedArraySpectrumPropagationLossModel::DoCalcRxPowerSpectralDensity()` and, in `ThreeGppSpectrumPropagationLossModel`, `SionnaRtSpectrumPropagationLossModel` and `TwoRaySpectrumPropagationLossModel`, the protected `GetLongTerm()`, `CalcLongTerm()`, `CalculateLongTermComponent()` and `CalcBeamformingGain()` methods now require the beamforming vectors as parameters. Subclasses must update their overrides; no deprecation is provided.
* (wifi) `WifiRemoteStationManager::GetCtsToSelfTxVector()` now takes the channel width of the data frame being protected, so that the returned TXVECTOR covers that bandwidth (using the non-HT duplicate format if wider than 20 MHz).

### Changes to build system

* (bindings) The minimum Python version for the Python bindings was raised from 3.8 to 3.10, and the required cppyy version from 3.1.2 to 3.5.0. Pip wheels are built for Python 3.10 to 3.14.
* The `src/test` module was removed; its tests were relocated into the test suites of the `csma`, `internet`, `network` and `traffic-control` modules.
* Added support for third-party header-only libraries in the `third-party/` directory, used to vendor `nlohmann/json`.
* Precompiled headers are now enabled on ClangCL, and multi-config generators (Visual Studio, Xcode) now build the configured build type instead of always building Debug.

### Changed behavior

* (aodv) `RoutingProtocol` aborts at initialization when its parameters violate RFC 3561 requirements or are physically impossible.
* (applications) Source applications (e.g., `UdpClient`) bind their socket to the address configured in the `Local` attribute, if any.
* (core) The `LogLevel` ordering has changed: `LOG_FUNCTION` is now the lowest (most verbose) level, ordered below `LOG_DEBUG`, and the numeric values of `LOG_LOGIC`, `LOG_DEBUG`, and `LOG_FUNCTION` (and the corresponding `LOG_LEVEL_*` masks) have changed accordingly. As a result, inclusive levels such as `LOG_LEVEL_LOGIC` and `LOG_LEVEL_DEBUG` no longer include `LOG_FUNCTION` messages; function tracing is now only included at `LOG_LEVEL_FUNCTION` (i.e., `level_function`) or `LOG_LEVEL_ALL`. Code that relies on the named enumerators or `NS_LOG` tokens is unaffected, but any code or scripts depending on the previous numeric values or on function traces appearing at the `logic`/`debug` levels must be updated. To recover the previous behavior, replace the former `level_logic` with `level_logic|function` (`LOG_LEVEL_LOGIC | LOG_FUNCTION` in code), and the former `level_debug` with `level_function` (`LOG_LEVEL_FUNCTION`).
* (core) `Config::SetDefault` sets an attribute declared by a parent TypeId when given the name of a derived TypeId, instead of silently failing; `CommandLine` captures `std::string` values containing spaces instead of truncating them at the first space.
* (core) The wall clock of `SystemWallClockMs` and of the realtime scheduler's synchronizer uses `std::chrono::steady_clock` instead of `system_clock`; `GetRealtime()` values no longer refer to the Unix epoch.
* (csma) Detaching a `CsmaNetDevice` from its channel sets the link down and fires the link-change callbacks.
* (internet) A router with no route to a destination returns an ICMP Destination Unreachable (net unreachable) to the source instead of silently dropping the packet. ICMPv4 and ICMPv6 checksums are verified on receipt when `Node::ChecksumEnabled()` is set.
* (internet) With SACK disabled (`ns3::TcpSocketBase::Sack` set to false), the TCP sender no longer marks a segment as lost when a cumulative ACK advances onto a segment that was only guessed to be SACKed from duplicate ACK counting. Such guesses are now cleared when the ACK advances outside of fast recovery or ends it. Simulations with SACK disabled will see fewer spurious fast retransmits and a larger congestion window; simulations with SACK enabled (the default) are unaffected.
* (lte) `GetLteRbgSize()` (and therefore `LteFfrAlgorithm::GetRbgSize()`) now aborts with an error message when given a downlink bandwidth outside the range of table 7.1.6.1-1 of 3GPP TS 36.213, instead of returning -1 and letting callers divide by it.
* (lte) A UE receiving an RRC Connection Reestablishment (or Reject) declares radio link failure instead of aborting with a fatal error.
* (mobility) `GeocentricConstantPositionMobilityModel::GetElevationAngle()` returns a negative angle for a terminal below the horizon, and its result no longer depends on the argument order.
* (network) `Socket` asserts that the IP TTL and IPv6 Hop Limit set on a packet are non-zero.
* (propagation) The 3GPP NTN propagation loss models return a finite large loss for links with a non-positive elevation angle, instead of an undefined value.
* (propagation) The ITU-R P.1411 NLOS-over-rooftop loss changes by a few dB for street orientations above 55 degrees, base stations below rooftop, and the metropolitan/medium-city environments; the 3GPP RMa/UMa/UMi breakpoint distance uses the exact speed of light (changes below 0.01 dB).
* (sixlowpan) Mesh-under forwarding on the receive path is no longer unconditional. A node relays received mesh-under packets only when both `UseMeshUnder` and `ForwardMesh` are enabled; a node with `UseMeshUnder` alone decodes and delivers mesh packets without relaying them; a node without `UseMeshUnder` receiving a mesh-under packet drops it with a warning (`DROP_MESH_NOT_ENABLED` in the drop trace), as this is a network misconfiguration. Previously, every node relayed mesh-under packets regardless of its configuration.
* (spectrum) `MultiModelSpectrumChannel` now evaluates a `PhasedArraySpectrumPropagationLossModel` with the beamforming vector that the transmitter's phased array had when the transmission started, instead of the one it holds when the signal arrives after the propagation delay. Results change only when that vector is modified while a signal is in flight.
* (spectrum) `ThreeGppChannelModel` now maps the rays of the two strongest clusters to sub-clusters following TR 38.901 Table 7.5-5; the mapping was previously shifted by one ray, so channel realizations change.
* (spectrum) `ThreeGppChannelModel` now applies a blockage attenuation of A dB to the LOS ray as the amplitude scaling `10^(-A/20)` instead of `10^(-A/10)`, halving the attenuation in dB that was previously applied.
* (spectrum) `ThreeGppChannelModel` now draws the cross-polarization power ratios in dB from the TR 38.901 Table 7.5-6 parameters; the previous draw was under-dispersed and about 3 dB under-powered, so channel realizations with dual-polarized antennas change.
* (spectrum) `ThreeGppChannelModel` now stores the LSP correlation matrices of TR 38.901 Table 7.5-6 in the 7-parameter order [SF,K,DS,ASD,ASA,ZSD,ZSA], the NLOS and O2I ones with an uncorrelated K entry, and always draws seven LSPs. Indoor (O2I) LOS links previously applied the LOS ordering to the 6x6 O2I matrix, reading shifted rows, and NLOS and O2I links now consume one more normal variate, so channel realizations change.
* (spectrum) `ThreeGppSpectrumPropagationLossModel` now refreshes its cached delay phasors whenever the cluster delays change, not only when their number changes; results of channel models that update the delays in place with an unchanged cluster count (the spatial consistency update) change.
* (spectrum) `ThreeGppChannelModel::WrapAngles` mirrors an out-of-range inclination through the pole (2 pi - theta, phi + pi) instead of subtracting pi; ray angles generated near the zenith or nadir change.
* (spectrum) `ThreeGppChannelModel` evaluates the antenna element field pattern with the direction-corrected ray angles on reversed-direction links (transmitter node id greater than receiver node id); NLOS channel power on such links with directional elements changes, by up to about 30 dB.
* (tcp) The PRR recovery algorithm, SACK-based loss detection and retransmission accounting were corrected (#1190, #1282, #1349, #1350, #1351), a receiver sends a window update when a read reopens a closed window (#125), and DCTCP halves ssthresh on inferred loss (#1012); TCP traces during loss recovery change.
* (wifi) `IdealWifiManager` records a 20 MHz observed width after a successful RTS on a 40 MHz channel, changing its rate selection on such channels.
* (mobility) `LeoCircularOrbitMobilityModel::GetVelocity()` now returns the rate of change of the ECEF position returned by `GetPosition()`, which includes the apparent motion caused by the Earth's rotation. It previously returned the orbital velocity of the non-rotating frame (magnitude `GetSpeed()`), and a vector pointing against the motion for inclinations above 90 degrees. Doppler shifts and relative speeds computed from it change.
* (mobility) `LeoCircularOrbitMobilityModel` now uses a retrograde orbit for an inclination above 90 degrees. It previously configured the prograde orbit of 180 degrees minus the inclination, because `GetAngularVelocity()` negated the rate for such inclinations in addition to the reversal already given by the plane orientation. `GetAngularVelocity()` is no longer negative, and the positions over time of satellites with an inclination above 90 degrees change.
* (mobility) `LeoCircularOrbitMobilityModel` now measures the two angles of `SetPosition()` as their names say: the first is the longitude of the ascending node and the second the argument of latitude from that node, so an argument of latitude of 0 places the satellite on the equator heading north. Previously the reference point was the northernmost point of the orbit, 90 degrees further along, with the first angle giving that point's longitude (90 degrees east of the node). Every satellite configured with a non-zero inclination moves a quarter orbit along its orbit and every orbital plane turns 90 degrees in longitude; the relative geometry of a constellation is unchanged.

## Changes from ns-3.47 to ns-3.48

### New API

* (core) The `Ptr` smart pointer class now provides a move constructor and a move assignment operator.
* (core) Added 3D and 2D Vector cross-product functions `CrossProduct()`.
* (lr-wpan) Added the `macCoordExtendedAddress` to the list of PIB attributes.
* (mobility) Added `LeoCircularOrbitMobilityModel` for simulating satellite mobility in circular Low Earth Orbit (LEO) using geocentric coordinates.
* (mobility) Added `GeocentricEcefMobilityModel` that extends `GeocentricConstantPositionMobilityModel` to return ECEF (Earth-Centered Earth-Fixed) coordinates from `GetPosition()` instead of ENU coordinates.
* (mobility) Added `LeoOrbitalShell` class for defining Walker Delta/Star orbital shells with altitude, inclination, number of orbital planes, and satellites per plane, with CSV serialization support.
* (mobility) Added a mobility model and helper for LEO satellite constellations
  * (mobility) Added `LeoCircularOrbitPositionAllocator` for allocating initial positions of satellites along a circular orbit, computing Right ascension of ascending node (RAAN) and perigee argument.
  * (mobility) Added `LeoOrbitNodeHelper` helper class for installing LEO satellite nodes from orbit definition files or `LeoOrbitalShell` objects.
  * (mobility) Added `GeographicPositions::LEO_EARTH_GGC` constant for the geocentric gravitational constant.
* (sixlowpan) Added support for 6LoWPAN Neighbor Discovery (RFC 6775), including the `SixLowPanNdProtocol` and a binding table for address registration. Border routers and nodes are installed via `SixLowPanHelper::InstallSixLowPanNdBorderRouter()` and `SixLowPanHelper::InstallSixLowPanNdNode()`.
* (spectrum) Added the Sionna RT channel model, including `SionnaRtChannelModel` and `SionnaRtSpectrumPropagationLossModel`, with scene loading, path solver configuration, delay normalization, and phased-array spectrum loss integration.
* (wifi) Added the `PsmTimeout` attribute to `DefaultPowerSaveManager` to keep STAs in PS mode awake for extra time before going to sleep
* (wifi) Added the `ListenAdvance` attribute to `DefaultPowerSaveManager` to make STAs in PS mode wake up some time in advance prior to the TBTT
* (wifi) Added `RrWifiQueueScheduler`, a round-robin MAC queue scheduler.

### Changes to existing API

* (network) The `Buffer::Iterator` methods `WriteHtolsbU[16,32,64]()` and `ReadLsbtohU[16,32,64]()` have been deprecated; use the documented `WriteU[16,32,64]()`/`ReadU[16,32,64]()` little-endian methods instead.
* (network) The `SequenceNumber` template class has been changed to allow sequence numbers with an arbitrary number of bits (e.g., 10 bits). As a consequence, the template signature is slightly changed, but the `typedef` versions `SequenceNumber[8,16,32]` are working as usual. Sequence numbers larger than 63 bits are not supported due to internal representation limitations.
* (sixlowpan) The boolean `Rfc6282` attribute of the `SixLowPanNetDevice` class has been removed and replaced by the `CompressionType` enum attribute, with values `HC1` (RFC4944) and `IPHC` (RFC6282). The default value (`IPHC`) preserves existing behavior. Scripts that previously set `Rfc6282` to `false` to select HC1 must now set `CompressionType` to `HC1`.
* (spectrum) `MultiModelSpectrumChannel::StartRx()` now takes a parameter struct instead of a list of arguments, for API stability.
* (wifi) The `PowerSaveMode` attribute of the `StaWifiMac` class has been deprecated in favor of the `PowerSaveMode` attribute of the `PowerSaveManager` class.
* (wifi) The `BeaconJitter` attribute of the `ApWifiMac` class is no longer constrained to be a uniform random variable, but it can be a random variable of any type (provided that generated values are comprised between 0 and 1).

### Changes to build system

* The minimum supported version of CMake was raised to version 3.25.
* The `./ns3 configure` command accepts a new `--preset <name>` option to load a configuration from a `CMakePresets.json` file. When a program is run via `./ns3 run`, the environment variables defined by the configured preset are also applied.
* Three-character aliases were added for the `./ns3` subcommands (for example, `bld` for `build`, `cfg` for `configure`, `cln` for `clean`, and `shw` for `show`) and for several `./ns3 show` subcommands (for example, `ver` for `version` and `tgt` for `targets`).
* `./ns3 run` now adds the active Python environment's site-packages directories to `PYTHONPATH`, so that installed Python modules are available to executed programs.

### Changed behavior

* (core) `CommandLine` now aborts when a duplicate parameter or option name is registered, rather than silently ignoring the duplicate.
* (network) `Ipv4Mask` now rejects impossible mask values.
* (wifi) An MLD now uses its link address (instead of its MLD address) when communicating with single-link devices (SLDs).
* (spectrum) Spectrum reception is skipped, and unnecessary spectrum conversions are avoided, when the transmitter and receiver spectrum models are orthogonal or fully aligned, improving performance without changing results.

## Changes from ns-3.46.1 to ns-3.47

### New API

* (applications) New IEEE 802.11ax evaluation methodology traffic generator applications have been added: `TgaxVideoTraffic` (video streaming), `TgaxVoipTraffic` (VoIP), `TgaxVdiTraffic` (virtual desktop infrastructure), and `RtMobileGamingTraffic` (real-time mobile gaming).
* (applications) New trace sources `SourceApplication::ConnectionSucceeded` and `SourceApplication::ConnectionFailed` have been added to report connection success/failure events.
* (core) Added `SystemPath::FindSelf()` to retrieve the full path to the running executable.
* (core) Added `NormalRandomVariable::GetStdDev()` and `NormalRandomVariable::SetStdDev()` convenience functions.
* (internet) Added support for TCP FACK (Forward Acknowledgement).
* (internet) Added IPv6 support to Global Routing.
* (internet) Added `PrintRoute` functionality to `GlobalRouting` similar to `TraceRoute`.
* (internet) Added attribute `TcpLedbat::AllowedIncrease` to control the ALLOWED_INCREASE parameter defined in RFC 6817.
* (internet) A new static function `Ipv[4,6]Address::CheckCompatible()` has been added to safely check if a string can be parsed as an IPv4 or IPv6 address.
* (lr-wpan) The `McpsDataIndication` parameters now include rssi value.
* (network) Added `std::hash` specialization for `Ipv4Address` and `Ipv6Address`, enabling their use in unordered containers.
* (propagation) Added 3GPP outdoor-to-indoor (O2I) penetration losses for sub-6 GHz frequencies according to TS 38.901 Table 7.4.3-3, including vehicular O2I penetration losses.
* (visualizer) Add support to `LrWpanNetDevice` in the PyViz visualizer.

### Changes to existing API

* (applications) Common logic for starting/stopping, socket management, protocol TypeId, and TX/RX trace sources has been refactored into the `SourceApplication` and `SinkApplication` base classes.
* (applications) The trace source `UdpServer::Rx` has a changed trace signature as a result of the move of this trace to the `SinkApplication` class.  Client code using this trace can either update to the new `Rx` trace signature or instead use the same trace sink function or method with the `SinkApplication::RxWithoutAddress` trace.
* (core) The `nstime.h` header no longer includes `event-id.h`. It is possible that code might fail to compile due to this change. Adding an include to `event-id.h` fixes the issue.
* (internet) Initializing a Ipv[4,6]Address from a string using the constructor or the `Set` function will result in a crash if the string can not be parsed as an IPv4 or IPv6 address.
* (internet) The `Ipv[4,6]Address::IsInitialized()` function has been deprecated and returns always `true`. The default value of Ipv4Address created with the constructor that takes no arguments is 0.0.0.0 (previously, it was 102.102.102.102), and an Ipv4Address instance can be checked against that unspecified address value (or use std::optional to denote an address that has not been set yet).
* (internet) The function `Ipv4InterfaceAddress::SetBroadcast` has been removed from the codebase because the broadcast address must be built from the IP address and mask.
* (internet-apps) The DHCPv6 model has been refactored, and now supports all the DUID types.
* (lr-wpan) Renamed `lr-wpan-pd-plme-sap-test` to `lr-wpan-phy-test` to improve clarity. Also this testsuite now includes an additional test called `LrWpanPhyCollisionTestCase`.
* (lr-wpan) The PHY now includes the processing of the preamble as well as registering the RSSI at the moment of receiving the packet.
* (network) Address type 0 was previously used as a wildcard. Type 0 is now disallowd for any practical use. In order to create an Address from raw bytes, you must now set the Address type beforehand. An example is in ArpHeader::Deserialize.
* (network) The address class comparison is now based on std::strong_ordering operator<=> comparison operator.
* (network) An empty (uninitialized) Address is now printed as "00-00:00".
* (visualizer) The namespace `visualizer` is now used for PyViz related classes.
* (visualizer) `PyViz` has been reformatted and modernized to current ns-3 standards.

### Changes to build system

* A new `NS3_CLANG_TIDY_FIX`/`--enable-clang-tidy-fix` option was added to use clang-tidy
static analysis and automatically apply fixes during build. Not every clang-tidy warning/error
has automatic fixes, and checks are performed only at build time. Thus requiring rebuilding
things to re-run checks. As an alternative, one can use `./ns3 run clang-tidy`. And to apply
fixes, use `./ns3 run "clang-tidy -fix"`.

### Changed behavior

* (wifi) `CcaEdThreshold` can be changed at run-time.
* (internet) Updated `TcpLedbat::CongestionAvoidance()` to compute `max_cwnd` as `flightsize + AllowedIncrease * MSS` by adding `m_allowedIncrease * tcb->m_segmentSize`, in accordance with RFC 6817.
* (internet) The default value of Ipv4Address created with the constructor that takes no arguments is 0.0.0.0 (previously, it was 102.102.102.102).
* (spectrum) The `UpdatePeriod` attribute of `ThreeGppChannelModel` previously enabled periodic i.i.d. updates of the channel model, but is now used to control spatially-consistent updates of the channel.
* (propagation) Fixed 3GPP low and high O2I loss distributions where `NormalRandomVariable` variance was incorrectly set with standard deviation values from TS 38.901 Table 7.4.3-2, resulting in lower than expected losses.
* (wifi) Fixed spurious CCA-BUSY notification after channel width has changed.
* (wifi) Fixed misuse of TX power and power level in `WifiRemoteStationManager`.

## Changes from ns-3.46 to ns-3.46.1

The ns-3.46.1 contains some small build system fixes discovered after the ns-3.46 release, and two
new module documentation chapters (see [RELEASE_NOTES.md](RELEASE_NOTES.md)). There are no API
changes, changes to how the build system works, or changed behavior of the models, compared with
the ns-3.46 release.

## Changes from ns-3.45 to ns-3.46

### New API

* (spectrum) Added the base `WraparoundModel`, which is retrieved from the associated objects of a spectrum channel, and then used to wraparound the transmitter mobility model during transmissions.
* (spectrum) Added the `HexagonalWraparoundModel`, which implements the wraparound for a hexagonal cell deployment, typical of cellular networks.
* (wifi) Added a `StaticWifiSetupHelper` to (optionally) setup Wi-Fi devices (associations, block ack agreements, EMLSR mode) at simulation start time, without actually exchanging management frames over the air.
to DisableScanning` attribute to `StaWifiMac` to disable channel scanning; it can be useful to set this attribute to false when a static setup is performed.
* (wifi) Added a new `EarlyTxopEndDetect` attribute to `EhtFrameExchangeManager` to control whether the Duration/ID value of the frame being transmitted or received by a device shall be used to early detect the end of an ongoing TXOP (held by another device).
* (wifi) Added a new `DisableScanning` attribute to `StaWifiMac` to disable channel scanning; it can be useful to set this attribute to false when a static setup is performed.
* (tcp) Added new attributes ``TcpSocketBase::UseAbe``, ``TcpCubic::BetaEcn``, ``TcpNewReno::BetaEcn``, ``TcpLinuxReno::BetaLoss``, ``TcpNewReno::BetaLoss``, ``TcpLinuxReno::BetaLoss`` and  to implement the Alternative Backoff with ECN (ABE) mechanism for NewReno and CUBIC. This mechanism is specified by RFC 8511.

### Changes to existing API

The wimax module was removed and moved to the ns-3 App Store.

* (antenna) Reformatted documentation.
* (documentation) Improve models documentation look and feel.
* (internet) Added check for longest prefix match in GlobalRouting.
* (lr-wpan) Debloat MAC PD-DATA.indication and reduce packet copies.
* (zigbee) Added group table.
* (zigbee) Added Groupcast (Multicast) support.
* (zigbee) Added basic APS layer support.
* (mobility) Mobility models now implement a Copy() function.
* (propagation) MatrixPropagationLossModels are now associated per NodeId, and not per mobility model objects.
* (propagation) Removed ThreeGppPropagationLossModel prologue function, added temporarily for ns-3.45 wraparound support.
* (spectrum) MobilityModels associated to devices are not passed to receptor in SpectrumChannel. A virtual mobility model object, created from a copy and subject to wraparound is passed in its place.
* (spectrum) SpectrumSignalParameters now includes an entry for the transmitter virtual mobility model.
* (zigbee) Several callback type definitions were moved from global to class scope, for the ZigbeeAps and ZigbeeNwk classes.

### Changes to build system

* Raised minimum C++ version from C++20 to C++23.
* Raised minimum CMake version from 3.13 to 3.20.
* Raised minimum Clang version from 11 to 17.
* Raised minimum GCC version from 10.1 to 11.0.
* Added support for ClangCL compiler (part of MSVC tools).
* Added ``GENERATE_EXPORT_HEADER`` flag to the CMake ``build_lib`` macro. It will generate a ``ns3/module-export.h`` header file, which defines a C++ macro``MODULE_EXPORT``. The macro must be used when declaring a class with static member variables, or a global variable exported by a library.

### Changed behavior

* (internet) ArpCache::Flush() and NdiscCache::Flush() no longer remove autogenerated entries.
* (internet) The Ipv[4,6]RawSocket now reflects the Linux implementation, meaning that fragmented packets are reassembled (fragments are not anymore received by the socket), and packets that are simply forwarded are not received by the socket either (fixes #809).
* (wifi) WiFi backoffs are now reset only if PHY went to sleep or off for more than a threshold, improving performance and compliance with standards.

## Changes from ns-3.44 to ns-3.45

### New API

* (network) Added a function to detect IPv4 APIPA addresses (169.254.0.0/16).
* (wifi) Added a new `AssocType` attribute to `StaWifiMac` to configure the type of association performed by a device, provided that it is supported by the standard configured for the device. By using this attribute, it is possible for an EHT single-link device to perform ML setup with an AP MLD and for an EHT multi-link device to perform legacy association with an AP MLD.
* (wifi) Added a new attribute `Per20CcaSensitivityThreshold` to `EhtConfiguration` for tuning the Per 20MHz CCA threshold when 802.11be is used.
* (wifi) Added a new `MaxRadioBw` attribute to `WifiPhy` to configure the maximum width supported by the radio.
* (wifi) Added a new attribute (`KeepMainPhyAfterDlTxop`) to the `AdvancedEmlsrManager` to control whether, after the end of a DL TXOP carried out on an aux PHY link, the main PHY shall stay on that link (for a switch main PHY back delay) in the attempt to gain an UL TXOP. This attribute is applicable to the case in which aux PHYs are not TX capable and do not switch link.

### Changes to existing API

* (core) ``Object::GetInstanceTypeId()`` can no longer be specialized by subclasses and any such subclass API should be deleted (the base class will handle it).
* (dsr) Reformatted documentation and added a new concept figure.
* (flow-monitor) Reformatted documentation and added a new concept figure.
* (internet-apps) Added a parameter to the RADVD helper to announce a prefix without the autoconfiguration flag.
* (internet-apps) Added `DhcpV6` application support.
* (lr-wpan) - Renamed example ``lr-wpan\examples\lr-wpan-mlme.cc`` to ``lr-wpan\examples\lr-wpan-beacon-mode.cc``.
* (lr-wpan) - Update correct use of extended addresses in ``lr-wpan\examples\lr-wpan-data.cc``.
* (wifi) Callbacks connected to the `WifiMac::IcfDropReason` trace source are now passed a `struct IcfDropInfo` object that has three fields indicating the reason for dropping the ICF, the ID of the link on which the ICF was dropped and the MAC address of the sender of the ICF.
* (wifi) Obsoleted the `Support40MHzOperation` and `Support160MHzOperation` attributes from the HT/VHT configurations. These capabilities are now directly derived from the `ChannelSettings` attribute.
* (wifi) The `EmlsrSwitchMainPhyBackTrace` has been extended to provide the time elapsed since the switch main PHY back timer started, the reason why the main PHY switches back before the expiration of the switch main PHY back timer and whether the main PHY is switching while it is requested to switch back.

### Changes to build system

* The ns-allinone release has been redesigned; it no longer includes ``netanim`` or ``bake`` but instead includes ns-3 plus compatible contributed modules.

### Changed behavior

* (docs) Models documentation format guidelines have been updated.
* (zigbee) Adjust pedantic link cost requirement in ``NeighborTable::LookUpForBestParent``, a minimum link cost of 3 is not required now.
* (wifi) Normal Ack, BlockAck and BlockAckReq frames are transmitted, if appropriate, as non-HT duplicate PPDUs on a bandwidth matching that of the data frame transmitted in the same frame exchange sequence.
* (wifi) Association Request/Response and Probe Request/Response frames are transmitted using single protection setting, i.e., the NAV is set to protect just the reception of the Ack response rather than the entire TXOP (those frames are transmitted via VO AC, which normally has a non-zero TXOP limit). As a consequence, a CF-End frame is not transmitted after the reception of the Ack.

## Changes from ns-3.43 to ns-3.44

### New API

* (antenna) Add `SymmetricAdjacencyMatrix` utility class, used to track the necessity of channel update between every `PhasedArrayModel` pair.
* (applications) Added two new base classes for source and sink applications, `SourceApplication` and `SinkApplication`, respectively.
* (applications) Added an `OnOffState` trace source to `OnOffApplication`, to track whether the application is transmitting or not.
* (wifi) Added a new **RobustAVStreamingSupported** attribute to `WifiMac` to enable 802.11aa features (GCR).
* (wifi) Changes have been made to the `WifiRemoteStationManager` interface for what concerns the update of the frame retry count of the MPDUs and the decision of dropping MPDUs (possibly based on the max retry limit). The `NeedRetransmission` method has been replaced by the `GetMpdusToDropOnTxFailure` method and the `DoNeedRetransmission` method has been replaced by the `DoGetMpdusToDropOnTxFailure` method. Also, the `DoIncrementRetryCountOnTxFailure` method has been added to implement custom policies for the update of the frame retry count of MPDUs upon transmission failure.
* (zigbee) Added Zigbee module support. The module includes a NWK layer with joining and routing capabilities. No APS layer included.

### Changes to existing API

* (applications) Deprecated attributes `RemoteAddress` and `RemotePort` in UdpClient, UdpTraceClient and UdpEchoClient. They have been combined into a single `Remote` attribute.
* (applications) Deprecated attributes `ThreeGppHttpClient::RemoteServerAddress` and `ThreeGppHttpClient::RemoteServerPort`. They have been combined into a single `ThreeGppHttpClient::Remote` attribute.
* (core) Deprecated `SUPPORTED`, `DEPRECATED` and `OBSOLETE` in `TypeId` class. They have been replaced by `SupportLevel::{SUPPORTED,DEPRECATED,OBSOLETE}`, respectively.
* (lr-wpan) ``LrWpanMac`` is now also aggregated to ``LrWpanNetDevice``.
* (stats) Deprecated ns3::NaN and ns3::isNaN to use std::nan and std::isnan in their place
* (tap-bridge) Deprecated "Gateway" attribute.
* (tap-bridge) Removed unused gateway option from tap-creator.
* (wifi) Added a new **ProtectedIfResponded** attribute to `FrameExchangeManager` to disable RTS/CTS protection for stations that have already responded to a frame requiring acknowledgment in the same TXOP, even if such frame had not been protected by RTS/CTS. The default value is true, even though it represents a change with respect to the previous behavior, because it is likely a more realistic choice.
* (wifi) Deprecated setters/getters of the {Ht,Vht,He}Configuration classes that trivially set/get member variables, which have been made public and hence accessible to users.
* (wifi) Trace source `QosTxop::BaEstablished` is extended to support GCR block ack agreements.

### Changes to build system

* !2319 Add support for clang-tidy-19
* !2251 Add msbuild and Visual Studio generator support to the ns3 script
* !2251 Use ccache with ClangCL/MSVC
* !2251 Provide option to generate export header from build_lib
* !2260 Scan for modules in the external contrib directory ../ns-3-external-contrib
* !2255 Exclude external imported targets from missing libraries check
* !2238 Prevent Python bindings from being enabled along with MPI

### Changed behavior

* (lr-wpan) !2334 Association: Fix the handling of situations where the association response commands arrives before the data request command acknowledgment that is supposed to precede it.

## Changes from ns-3.42 to ns-3.43

### New API

* (applications) A new trace source `BulkSendApplication::TcpRetransmission` has been added for tracing TCP retransmissions.
* (core) Added `LaplacianRandomVariable` class implementing the Laplacian random variable, and `LargestExtremeValueRandomVariable` class implementing the Largest Extreme Value random variable.
* (lr-wpan) Added a new test to `lr-wpan-cca-test.cc` suite. The added test demonstrates a known CCA vulnerability window.
* (tcp) A new trace source `TcpSocketBase::LastRtt` has been added for tracing the last RTT sample observed. The existing trace source `TcpSocketBase::Rtt` is still providing the smoothed RTT, although it had been incorrectly documented as providing the last RTT.
* (wifi) Added a new trace source to `WifiPhy`: **PhyRxMacHeaderEnd**, which is fired when the reception of the MAC header of an MPDU is completed and provides the MAC header and the remaining PSDU duration. The trace source is actually fired when the new **NotifyMacHdrRxEnd** attribute of `WifiPhy` is set to true (it is set to false by default).
* (wifi) WifiHelper::SetStandard() method now accepts selected string values in addition to enum argument.
* (wifi) Added a new method **SetPcapCaptureType** to `WifiPhyHelper` to control how PCAPs are generated for MLD devices.
* (wifi) New trace helper `WifiTxStatsHelper` for providing Wi-Fi MAC-level transmission statistics.

### Changes to existing API

* (core) Deprecated struct `TypeTraits`. Functionality provided by the standard library header `<type_traits>` should be used instead.
* (core) Add `AddDeprecatedName` to TypeId. This allows for TypeIds to transition to name TypeIds that use namespaces while still supporting the old name.
* (energy) Energy module TypeId now uses the name that includes the namespace `ns3::energy`, the old name is now deprecated.
* (energy) Documentation was extended and reformatted.
* (lr-wpan) Lr-wpan module TypeId now uses the name that includes the namespace `ns3::lrwpan`, the old name is now deprecated.
* (lr-wpan) Attribute `macBeaconPayload` in `MacPibAttributes` is now a `std::vector<uint8_t>` instead of a packet pointer.
* (lr-wpan) Removes the word `address` from the MAC address prefix when `LOG_PREFIX_FUNC` is used.
* (lr-wpan) Removes the word `address` from the CSMA-CA logs prefix when `LOG_PREFIX_FUNC` is used.
* (lr-wpan) Added `AssignStreams` function to the MAC.
* (lr-wpan) Attribute `macRxOnWhenIdle` added to the supported attributes in `MacPibAttributes`.
* (lr-wpan) Attribute `macPromiscuousMode` added to the supported attributes in `MacPibAttributes`.
* (lr-wpan) Attribute `macAssociatePermit` added to the supported attributes in `MacPibAttributes`.
* (lr-wpan) Attribute `pCurrentChannel` added to the supported attributes in `MacPibAttributes`.
* (lr-wpan) Attribute `pCurrentPage` added to the supported attributes in `MacPibAttributes`.
* (lr-wpan) Documentation was extended and reformatted.
* (wifi) The `WifiHelper::AssignStreams()` method has been made static.
* (wifi) Attribute `ChannelSettings` has been changed to allow configuration of non-contiguous operating channels by specifying each 80 MHz segment. It has changed from TupleValue to AttributeContainerValue, but the configuration of contiguous channels using a StringValue still works as before.

### Changes to build system

* Module libraries targets names have their "lib" prefixes removed. This affects target selection within IDEs and ns-3 importing via CMake.

### Changed behavior

* (lr-wpan) Beacons are now transmitted using CSMA-CA when requested from a beacon request command.
* (lr-wpan) Upon a beacon request command, beacons are transmitted after a jitter to reduce the probability of collisions.
* (tcp) TCP Proportional Rate Reduction (PRR) recovery has been aligned to the updates in draft-ietf-tcpm-prr-rfc6937bis

## Changes from ns-3.41 to ns-3.42

### New API

* (antenna) Added `CircularApertureAntennaModel` class which characterizes the antenna gain pattern of the reflector antenna with circular aperture described in 3GPP TR 38.811 v15.4.0, Section 6.4.1
* (core) Objects now can be aggregated to multiple objects though the `Object::UnidirectionalAggregateObject` function. Objects aggregated in such a way can not use `GetObject` to access the objects they are aggregated to.
* (core) Added `TestVector` iterators and dot product operator for `Vector2D` and `Vector3D` types
* (mobility) Added a new mobility model `GeocentricConstantPositionMobilityModel` for orbital and/or aerial nodes, and coordinate conversion methods between geocentric and topocentric coordinate systems
* (propagation, spectrum)  Added 3GPP 38.811 Non-Terrestrial Networks (NTNs) channel model. Specifically, the large-scale phenomena have been implemented by extending `ThreeGppPropagationLossModel` with classes representing the various NTN propagation scenarios  (Dense Urban, Urban, Rural and Suburban), while the frequency-dependent phenomena have been implemented by defining the corresponding scenarios in `ThreeGppChannelModel`.
* (network) Added `ApplicationHelper` helper class to create and install applications, removing redundant code in existing helpers and reducing the burden to add yet another helper when a new application model is added.
* (wifi) Added a new **SingleRtsPerTxop** attribute to `WifiDefaultProtectionManager`, which, if set to true, prevents to use protection mechanisms (RTS or MU-RTS) more than once in a TXOP (unless required for specific purposes, such as transmitting an Initial Control Frame to an EMLSR client).
* (wifi) Added a new **RtsCtsTxDurationThresh** to `WifiRemoteStationManager` to enable RTS/CTS protection based on the TX duration of the data frame. Both the value of this attribute and the value of the existing **RtsCtsThreshold** attribute are evaluated: if either of the thresholds (or both) is exceeded, RTS/CTS is used.
* (wifi) New trace helper `WifiPhyRxTraceHelper` for detailed tracing of Wi-Fi Phy reception events
* (wifi) New trace sources `WifiPhy::SignalTransmission`, `SpectrumWifiPhy::SignalArrival`, and `YansWifiPhy::SignalArrival`
* (wifi) New trace sources `WifiPhyStateHelper::RxOutcome` and`WifiPhy::PhyRxPpduDrop`, to support additional tracing.

### Changes to existing API

* (applications) Applications have a new Attribute to set the IPv4 ToS field.
* (core) Deprecated enum `TestDuration` in `TestCase` class. It has been replaced by enum class `Duration`.
* (core) In `TestSuite` class, deprecated `ALL`, `UNIT`, `SYSTEM`, `EXAMPLE` and `PERFORMANCE`. They have been replaced by `Type::ALL`, `Type::UNIT`, `Type::SYSTEM`, `Type::EXAMPLE` and `Type::PERFORMANCE`, respectively.
* (core) Deprecated `EventId::IsRunning()`. It has been replaced with `EventId::IsPending()`.
* (energy) The model library code of the energy module now uses the nested namespace `energy`.
* (lr-wpan) `MacPibAttributeIdentifier` attribute ids are now standard compliant.
* (lr-wpan) Multiple new identifiers added to `MacPibAttributeIdentifier`.
* (lr-wpan) Adds standard version comments to `MLME-GET.request` function.
* (lr-wpan) In the MAC layer, renamed `m_selfExt` to the variable `m_macExtendedAddress` to make it consistent with the standard specification.
* (lr-wpan) The Lr-wpan module now uses the namespace `lrwpan`.
* (lr-wpan) The model library code of the lr-wpan module now uses the nested namespace `lrwpan`.
* (lr-wpan) The `LrWpan` prefix of variables, structs and enumerations in the PHY and MAC was shorten to reflect the recent namespace change.
* (wifi) Deprecated `WIFI_TID_TO_LINK_MAPPING_{NOT_SUPPORTED,SAME_LINK_SET,ANY_LINK_SET}`. They have been replaced by `WifiTidToLinkMappingNegSupport::{NOT_SUPPORTED,SAME_LINK_SET,ANY_LINK_SET}`, respectively.
* (wifi) Deprecated `{IDLE, CCA_BUSY, TX, RX, SWITCHING, SLEEP, OFF}`. They have been replaced by `WifiPhyState::{IDLE, CCA_BUSY, TX, RX, SWITCHING, SLEEP, OFF}`, respectively.
* (wifi) Obsoleted **Txop** attributes `MinCw`, `MaxCw`, `Aifsn` and `TxopLimit`. The corresponding attributes for multi-link devices (`MinCws`, `MaxCws`, `Aifsns` and `TxopLimits`) can be used instead.

### Changes to build system

* Removed support of the `experimental/filesystem` library, in favor of the official `filesystem` library.
* Fixed static and monolib builds when linking to a non ns-3 module library.

### Changed behavior

* (mobility) Fixed the corner rebound direction in `RandomWalk2d[Outdoor]MobilityModel` and the initial direction in case of node starting from a border or corner.
* (tcp) TcpCubic and TcpLinuxReno will no longer grow their congestion window when application-limited, now matching Linux behavior

## Changes from ns-3.40 to ns-3.41

### New API

* (core) Added `BernoulliRandomVariable` class implementing the bernoulli random variable, and `BinomialRandomVariable` class implementing the binomial random variable.
* (core) Added wrapper around `UniformRandomVariable` to meet the C++11 requirements of UniformRandomBitGenerator.
* (core) Added method to `GetStopEvent()` from `Simulator`
* (internet) It is now possible to set the TOS field for IPv4 ICMP Echo Requests/Responses, via a new `Tos` attribute.
* (spectrum) `SpectrumSignalParameters` is extended to include two new members called: `spectrumChannelMatrix` and `precodingMatrix` which are the key information needed to support MIMO simulations.
* (spectrum) `SpectrumChannel::AssignStreams()` is added, to allow random variable stream assignment for all propagation loss and delay models added to the channel.
* (wifi) Added new attribute `ChannelAccessManager:GenerateBackoffIfTxopWithoutTx` to invoke the backoff procedure when an AC gains the right to start a TXOP but it does not transmit any frame, provided that the queue is not actually empty. No transmission may occur,e.g., due to constraints associated with EMLSR operations. This possibility is specified by the current draft revision of the IEEE 802.11 standard.

### Changes to existing API

* (antenna) `UniformPlannarArray` has new attributes `NumVerticalPorts`, `NumHorizontalPorts`, and `IsDualPolarized`.
* (antenna) `GetNumberOfElements` is renamed to `GetNumElems` for the sake of simplifying the long lines of code that use complex mathematical expressions.
* (core) The EnumValue class now also supports enum class in addition to plain enums.  As a result of this change, attributes that wrap enums must update the syntax for the `MakeEnumAccessor` method call. Where you once were able to write, for example (from attribute-test-suite.cc):

  ```cpp
  MakeEnumAccessor(&AttributeObjectTest::m_enum),
  ```

  you must now write it with a template parameter such as:

  ```cpp
  MakeEnumAccessor<Test_e>(&AttributeObjectTest::m_enum),
  ```

* (internet) Deprecated `Ipv4::WeakEsModel` and `Ipv4::GetWeakEsModel()`, `Ipv4::SetWeakEsModel(bool)` methods. Moved `Ipv6L3Protocol::StrongEndSystemModel` to `Ipv6::StrongEndSystemModel` and added `Ipv4::StrongEndSystemModel` with corresponding `GetStrongEndSystemModel()` and `SetStrongEndSystemModel(bool)` methods to improve end system model configuration options.
* (lr-wpan) Change the CapabilityField parameter in `LrWpanMac::MlmeAssociateRequest` and `LrWpanMac::MlmeAssociateIndication` to a standard bitmap.
* (lr-wpan) Change the MAC SuperframeField usage to a standard bitmap, this change impact parameters in the `BeaconPayloadHeader`.
* (lr-wpan) Create a new abstract class that defines the form of any Lr-wpan MAC layers (`LrWpanMacBase`).
* (lr-wpan) Add the capability to see the enum values of the MAC transition states in log prints for easier debugging.
* (lr-wpan) Group MAC status enumerations into a single `LrWpanMacStatus` enumeration in `lr-wpan-mac-base.h.`
* The spelling of the following files, classes, functions, constants, defines and enumerated values was corrected; this will affect existing users who were using them with the misspelling.
  * (lte) Struct member `fdbetsFlowPerf_t::lastTtiBytesTrasmitted` in file `fdbet-ff-mac-scheduler.h` was renamed `fdbetsFlowPerf_t::lastTtiBytesTransmitted`.
  * (lte) Struct member `tdbetsFlowPerf_t::lastTtiBytesTrasmitted` in file `tdbet-ff-mac-scheduler.h` was renamed `fdbetsFlowPerf_t::lastTtiBytesTransmitted`.
  * (lte) Struct member `pfsFlowPerf_t::lastTtiBytesTrasmitted` in file `pf-ff-mac-scheduler.h` was renamed `fdbetsFlowPerf_t::lastTtiBytesTransmitted`.
* (sixlowpan) Remove `ForceEtherType` and `EtherType` attributes, and use RFC 7973 EtherType for interfaces supporting an EtherType.
* (spectrum) `PhasedArraySpectrumPropagationLossModel::CalcRxPowerSpectralDensity` return type is changed from `Ptr<SpectrumValue>` to `Ptr<SpectrumSignalParameters>` to support MIMO, because when multiple transmit and receive antenna ports are present, it is not enough to have a single PSD (represented by `Ptr<SpectrumValue>`) but also the 3D channel matrix is needed per receive and transmit antenna port. Notice that `CalcRxPowerSpectralDensity` is typically called from within `MultiModelSpectrumChannel`, but if some external ns-3 module is calling directly this function, it can still access to its original return value through `Ptr<SpectrumSignalParameters>` which contains `Ptr<SpectrumValue>`.
* (wifi) The `HeConfiguration::MpduBufferSize` attribute is now obsolete. Use the `WifiMac::MpduBufferSize` attribute instead.
* (wifi) The `LinkSetupCanceled` trace source of `StaWifiMac` has been obsoleted because disassociation does not occur at link level for non-AP MLDs.
* (wifi) The default value for `WifiRemoteStationManager::RtsCtsThreshold` has been increased from 65535 to 4692480.
* (wifi) `SpectrumWifiHelper::SpectrumChannelSwitched()` is now static

### Changes to build system

* In preparation to enable C++20, the following actions have been taken due to compiler issues:
  * Precompiled headers have been disabled in GCC versions >= 12.2.
  * The `restrict` warning has been disabled in GCC versions 12.1-12.3.1.
* Raised minimum CMake version to 3.13.
* Raised minimum C++ version to C++20.
* Added guard rails for scratch targets missing or containing more than one `main` function.

### Changed behavior

* (sixlowpan) Now uses RFC 7973 Ethertype by default
* (spectrum) SpectrumChannel objects and the loss/delay models attached are now automatically initialized (Object::Initialize) at time zero
* (tcp) TCP Cubic (the default congestion control in ns-3) now supports TCP-friendliness by default (see RFC 9438 Section 4.3), making the congestion window growth somewhat more aggressive.  This follows the default Linux behavior.
* (wifi) Increase the duration of the timer started when waiting for an ADDBA_RESPONSE from 1ms to 5ms to better account for the time required by the recipient to access the medium and complete the frame exchange (which may involve protection with (MU-)RTS/CTS).

## Changes from ns-3.39 to ns-3.40

### New API

* (energy) Added `GenericBatteryModel` to the energy module with working examples, and support for battery presets and cell packs.
* (lr-wpan) Added the functions to set or get the capability field via bitmap (a 8 bit int).
* (lr-wpan) Added the possibility to obtain the LQI from a received `MlmeAssociateIndicationParams`.
* (wifi) Added new helper methods to SpectrumWifiPhyHelper to allow flexible configuration for the mapping between spectrum PHY interfaces and PHY instances.
* (wifi) Added new trace sources to `WifiPhy`: **OperatingChannelChange**, which is fired when the operating channel of a PHY is changed.
* (wifi) The attribute `WifiPhy::Antennas` is extended to support up to 8 antennas.

### Changes to existing API

* (core) Removed private class `EmpiricalRandomVariable::ValueCDF` in favor of `std::map`.
* (lr-wpan) Removed unnecessary bcst filter from `LrWpanMac::PdDataIndication` which also blocked the correct reception of beacon request commands.
* (wifi) The attribute `WifiPhy::Antennas` is extended to support up to 8 antennas.
* (wifi) `StaWifiMac::MacState` enum is now public, and `WifiMacHeader` can be subclassed

### Changes to build system

* Added support for Vcpkg and CPM package managers

### Changed behavior

* (core) `EmpiricalRandomVariable` CDF pairs can now be added in any order.
* (core) `EmpiricalRandomVariable` no longer requires that a CDF pair with a range value exactly equal to 1.0 be added (see issue #922).
* (wifi) Upon ML setup, a non-AP MLD updates the IDs of the setup links to match the IDs used by the AP MLD.
* (wifi) Attribute **TrackSignalsFromInactiveInterfaces** in SpectrumWifiPhy has been defaulted to be enabled.

## Changes from ns-3.38 to ns-3.39

### New API

* (lr-wpan) Added support for orphan scans. Orphan scans can now be performed using the existing `LrWpanMac::MlmeScanRequest`; This orphan scan use the added orphan notification commands and coordinator realignment commands. Usage is shown in added `lr-wpan-orphan-scan.cc` example and in the `TestOrphanScan` included in `lr-wpan-mac-test.cc`.
* (network) Added `Mac64Address::ConvertToInt`. Converts a Mac64Address object to a uint64_t.
* (network) Added `Mac16Address::ConvertToInt`. Converts a Mac16Address object to a uint16_t.
* (network) Added `Mac16Address::Mac16Address(uint16t addr)` and `Mac16Address::Mac64Address(uint64t addr)` constructors.
* (lr-wpan) Added `LrwpanMac::MlmeGetRequest` function and the corresponding confirm callbacks as well as `LrwpanMac::SetMlmeGetConfirm` function.
* (applications) Added `Tx` and `TxWithAddresses` trace sources in `UdpClient`.
* (spectrum) Added `SpectrumTransmitFilter` class and the ability to add them to `SpectrumChannel` instances.
* (stats) Added `Histogram::Clear` function to clear the histogram contents.
* (wifi) Added `WifiBandwidthFilter` class to allow filtering of out-of-band Wi-Fi signals.
* (flow-monitor) Added `FlowMonitor::ResetAllStats` function to reset the FlowMonitor statistics.

### Changes to existing API

* The spelling of the following files, classes, functions, constants, defines and enumerated values was corrected; this will affect existing users who were using them with the misspelling.
  * (dsr) Class `DsrOptionRerrUnsupportHeader` from `dsr-option-header.h` was renamed `DsrOptionRerrUnsupportedHeader`.
  * (internet) Enumerated value `IPV6_EXT_AUTHENTIFICATION` from `ipv6-header.h` was renamed `IPV6_EXT_AUTHENTICATION`.
  * (lr-wpan) Constant `aMaxBeaconPayloadLenght` from `lr-wpan-constants.h` was renamed `aMaxBeaconPayloadLength`.
  * (lte) Enumeration `ControPduType_t` from `lte-rlc-am-header.h` was renamed `ControlPduType_t`.
  * (lte) Function `LteUeCphySapProvider::StartInSnycDetection()` from `lte-ue-cphy-sap.h` was renamed `LteUeCphySapProvider::StartInSyncDetection()`.
  * (lte) Function `MemberLteUeCphySapProvider::StartInSnycDetection()` from `lte-ue-cphy-sap.h` was renamed `MemberLteUeCphySapProvider::StartInSyncDetection()`.
  * (lte) Function `LteUePhy::StartInSnycDetection()` from `lte-ue-phy.h` was renamed `LteUePhy::StartInSyncDetection()`.
  * (lte) Function `DoUlInfoListElementHarqFeeback` from `lte-enb-phy-sap.h` and `lte-enb-mac.h` was renamed `DoUlInfoListElementHarqFeedback`.
  * (lte) Function `DoDlInfoListElementHarqFeeback` from `lte-enb-phy-sap.h` and `lte-enb-mac.h` was renamed `DoDlInfoListElementHarqFeedback`.
  * (mesh) Function `PeerManagementProtocolMac::SetPeerManagerProtcol` from `peer-management-protocol-mac.h` was renamed `PeerManagementProtocolMac::SetPeerManagerProtocol`.
  * (network) File `lollipop-comparisions.cc` was renamed `lollipop-comparisons.cc`.
  * (network) Attribute `currentTrimedFromStart` from `packet-metadata.h` was renamed `currentTrimmedFromStart`.
  * (network) Attribute `currentTrimedFromEnd` from `packet-metadata.h` was renamed `currentTrimmedFromEnd`.
  * (sixlowpan) Function `SixLowPanNetDevice::Fragments::GetFraments` from `sixlowpan-net-device.cc` was renamed `SixLowPanNetDevice::Fragments::GetFragments`.
  * (wave) Function `OcbWifiMac::CancleTx()` from `ocb-wifi-mac.h` was renamed `OcbWifiMac::CancelTx()`.
  * (wifi) Attribute `m_succesMax1` from `aparf-wifi-manager.h` was renamed `m_successMax1`.
  * (wifi) Attribute `m_succesMax2` from `aparf-wifi-manager.h` was renamed `m_successMax2`.
  * (wifi) Enumerated value `MDAOP_ADVERTISMENT_REQUEST` from `mgmt-headers.h` was renamed `MDAOP_ADVERTISEMENT_REQUEST`.
  * (wifi) Enumerated value `MDAOP_ADVERTISMENTS` from `mgmt-headers.h` was renamed `MDAOP_ADVERTISEMENTS`.
  * (wifi) Define `IE_BEAMLINK_MAINENANCE` from `wifi-information-element.h` was renamed `IE_BEAMLINK_MAINTENANCE`.
  * (wimax) Attribute `m_nrRecivedFecBlocks` from `simple-ofdm-wimax-phy.h` was renamed `m_nrReceivedFecBlocks`.
* (lr-wpan) Updated `LrWpanPhy::PlmeSetAttribute` and `LrWpanPhy::PlmeGetAttribute` (Request and Confirm) to use smart pointers.
* (lr-wpan) Modified `LrWpanPhy::PlmeGetAttributeRequest` to include support for a few attributes (none were supported before the change).
* (lr-wpan) Added `macShortAddress`, `macExtendedAddress` and `macPanId` to the attributes that can be use with MLME-GET and MLME-SET functions.
* (wifi) The QosBlockedDestinations class has been removed and its functionality is now provided via a new framework for blocking/unblocking packets that is based on the queue scheduler.
* (internet) The function signature of `Ipv4RoutingProtocol::RouteInput` and `Ipv6RoutingProtocol::RouteInput` have changed. The `UnicastForwardCallback` (ucb), `MulticastForwardCallback` (mcb), `LocalDeliverCallback` (lcb) and `ErrorCallback` (ecb) should now be passed as const references.
* (olsr) The defines `OLSR_WILL_*` have been replaced by enum `Willingness`.
* (olsr) The defines `OLSR_*_LINK` have been replaced by enum `LinkType`.
* (olsr) The defines `OLSR_*_NEIGH` have been replaced by enum `NeighborType`.
* (wifi) The `WifiCodeRate` typedef was converted to an enum.
* (internet) `InternetStackHelper` can be now used on nodes with an `InternetStack` already installed (it will not install IPv[4,6] twice).
* (lr-wpan) Block the reception of orphan notification commands to devices other than PAN coordinators or coordinators.
* (lr-wpan) Block the reception of broadcast messages in the same device that issues it. This is done in both cases when the src address is either short or extended address.
* (lr-wpan) Adds a new variable flag `m_coor` to the MAC to differentiate between coordinators and PAN coordinators.
* (lte) Add support for DC-GBR. The member `QosBearerType_e` of the structure `LogicalChannelConfigListElement_s` is extended to include DC-GBR resource type. Based on this change, the method **IsGbr** of `EpsBearer`, is renamed to **GetResourceType**. LTE code using this method, is updated according to this change.
* (lte) The `EpsBearer` is extended to include 3GPP Release 18 5QIs.
* (lte) Add PDCP discard timer. If enabled using the attribute `EnablePdcpDiscarding`, in case that the buffering time (head-of-line delay) of a packet is greater than the PDB or a value set by the user, it will perform discarding at the moment of passing the PDCP SDU to RLC.
* (lte) Centralize the constants `MIN_NO_CC` and `MAX_NO_CC`, declared in multiple header files, into the header `lte-common.h`.
* (wave) The Wave module was removed from the codebase due to lack of maintenance

### Changes to build system

### Changed behavior

* (core) The priority of `DEBUG` level logging has been lowered from just below `WARN` level to just below `LOGIC` level.
* (buildings) Calculation of the O2I Low/High Building Penetration Losses based on 3GPP 38.901 7.4.3.1 was missing. These losses are now included in the pathloss calculation when buildings are present.
* (network) The function `Buffer::Allocate` will over-provision `ALLOC_OVER_PROVISION` bytes when allocating buffers for packets. `ALLOC_OVER_PROVISION` is currently set to 100 bytes.
* (wifi) By default, the `SpectrumWifiHelper` now adds a `WifiBandwidthFilter` to discard out-of-band signals before scheduling them on the receiver.  This should not affect the simulated behavior of Wi-Fi but may speed up the execution of large Wi-Fi simulations.
* (wifi) Protection mechanisms (e.g., RTS/CTS) are not used if destinations have already received (MU-)RTS in the current TXOP
* (wifi) Protection mechanisms can be used for management frames as well (if needed)

## Changes from ns-3.37 to ns-3.38

### New API

* (core) Added new template classes `ValArray` and `MatrixArray` to represent efficiently 1D, 2D and 3D arrays. `ValArray` implements basic efficient storage of such structures and the basic operations, while `MatrixArray` allows to represent 3D arrays as arrays of mathematical matrices and invoke different mathematical operations on the arrays of matrices: multiplication, transpose, hermitian transpose, etc. `MatrixArray` can use Eigen to perform computationally complex operations.
* (core) Added several macros in **warnings.h** to silence compiler warnings in specific sections of code. Their use is discouraged, unless really necessary.
* (lr-wpan) Added beacon payload handle support (MLME-SET.request) in  **LrWpanMac**.
* (lr-wpan) `LrWpanPhy::SetRxSensitivity` now supports the setting of Rx sensitivity.
* (lr-wpan) `LrWpanNetDevice::SetPanAssociation` is introduced to create more complex topologies (multi-hop) using a manual association.
* (netanim) Added a helper function to update the size of a node
* (network) Added class `TimestampTag` for associating a timestamp with a packet.
* (spectrum) A new fast-fading model `TwoRaySpectrumPropagationLossModel` has been added. This model serves as a performance-oriented alternative to the `ThreeGppSpectrumPropagationLossModel` and `ThreeGppChannelModel` classes, and it has been designed with the goal of providing end-to-end channel samples which are statistically close to the ones generated by the latter.
* (wifi) Added a new attribute **NMaxInflights** to QosTxop to set the maximum number of links on which an MPDU can be simultaneously in-flight.
* (wifi) New API has been introduced to support 802.11be Multi-Link Operations (MLO)
* (wifi) New API has been introduced to support 802.11ax dual NAV, UL MU CS, and MU-RTS/CTS features
* (wifi) Added a new attribute **TrackSignalsFromInactiveInterfaces** to SpectrumWifiPhy to select whether it should track signals from inactive spectrum PHY interfaces.

### Changes to existing API

* (antenna, spectrum) `ComplexVector` definition has changed. Its API is implemented in `MatrixArray`. Some functions such as `push_back` and `resize` are not supported any more. On the other hand, the size initialization through constructor and access operator[] are maintained. Instead of `size ()` users can call `GetSize()`.
* (internet) TCP Westwood model has been removed due to a bug in BW estimation documented in <https://gitlab.com/nsnam/ns-3-dev/-/issues/579>. The TCP Westwood+ model is now named **TcpWestwoodPlus** and can be instantiated like all the other TCP flavors.
* (internet) `TcpCubic` attribute `HyStartDetect` changed from `int` to `enum HybridSSDetectionMode`.
* (internet-apps) Added class `Ping` for a ping model that works for both IPv4 and IPv6.  Classes `v4Ping` and `Ping6` will be deprecated and removed in the future, replaced by the new `Ping` class.
* (lr-wpan) Added file `src/lr-wpan/model/lr-wpan-constants.h` with common constants of the LR-WPAN module.
* (lr-wpan) Removed the functions `LrWpanCsmaCa::GetUnitBackoffPeriod()` and `LrWpanCsmaCa::SetUnitBackoffPeriod()`, and moved the constant `m_aUnitBackoffPeriod` to `src/lr-wpan/model/lr-wpan-constants.h`.
* (lr-wpan) `LrWpanHelper::CreateAssociatedPan` replace `LrWpanHelper::AssociateToPan` and is able to create an associated PAN of the devices with both short addresses (16-bits) and extended addresses (EUI-64 bits).
* (wifi) `SpectrumWifiPhy::SetChannel` has been renamed to `SpectrumWifiPhy::AddChannel` and has one additional parameter (optional) to indicate the frequency range that is covered by the provided spectrum channel. By default, the whole wifi spectrum channel is considered.
* The `WifiSpectrumHelper::SetChannel` functions used for MLO do no longer take a link ID parameter, but instead takes the frequency range covered by the spectrum channel and have been renamed to `WifiSpectrumHelper::AddChannel`. The remaining `WifiSpectrumHelper::SetChannel` functions assume the whole wifi spectrum range is used by the spectrum channel.

### Changes to build system

* Added NinjaTracing support.
* Check if the ccache version is equal or higher than 4.0 before enabling precompiled headers.
* Improved bindings search for linked libraries and their include directories.
* Added `./ns3 distclean` option. It removes the same build artifacts as `./ns3 clean`, along with documentation, python and test artifacts.

### Changed behavior

* (applications) **UdpClient** and **UdpEchoClient** MaxPackets attribute is aligned with other applications, in that the value zero means infinite packets.
* (network) **Ipv4Address** and **Ipv6Address** now do not raise an exception if built from an invalid string. Instead the address is marked as not initialized.
* (tests) The test runner test.py will exit if no TestSuite is specified.
* (wifi) Control frames (specifically, BlockAckRequest and MU-BAR Trigger Frames) are stored in the wifi MAC queue and no longer in a dedicated BlockAckManager queue
* (wifi) BSSIDs are no longer hashed by the ApInfo comparator because it may lead to different results on different platforms

## Changes from ns-3.36 to ns-3.37

### New API

* (internet) In `src/internet`, several changes were made to enable auto-generated neighbor caches:
  * A new helper (NeighborCacheHelper) was added to set up auto-generated neighbor cache.
  * New NUD_STATE `STATIC_AUTOGENERATED`  was added to help the user manage auto-generated entries in Arp cache and Ndisc cache.
  * Add new callbacks RemoveAddressCallback and AddAddressCallback to dynamically update neighbor cache during addresses are removed/added.
  * Add NeighborCacheTestSuite to test auto-generated neighbor cache.
* (lr-wpan) Adds support for **LrWpanMac** devices association.
* (lr-wpan) Adds support for **LrWpanMac** energy detection (ED) scan.
* (lr-wpan) Adds support for **LrWpanMac** active and passive scan.
* (lr-wpan) Adds support for channel paging to the **LrWpanPhy** (only placeholder, a single modulation/band is currently supported).
* (lr-wpan) Add **LrWpanMac** packet traces and queue limits to Tx queue and Ind Tx queue.
* (propagation) Add O2I Low/High Building Penetration Losses in 3GPP propagation loss model (`ThreeGppPropagationLossModel`) according to **3GPP TR 38.901 7.4.3.1**. Currently, UMa, UMi and RMa scenarios are supported.
* (wifi) Added a new attribute **MaxTbPpduDelay** in HeConfiguration for configuring the maximum delay with which a TB PPDU can arrive at the AP after the first TB PPDU in order to be decoded properly. If the delay is higher than **MaxTbPpduDelay**, the TB PPDU is discarded and treated as interference.
* (wifi) Added new methods (**ConfigHtOptions**, **ConfigVhtOptions**, **ConfigHeOptions** and **ConfigEhtOptions**) to `WifiHelper` to configure HT/VHT/HE/EHT options listed as attributes of the respective Configuration classes through the wifi helper.
* (wifi) Added new attributes (**AccessReqInterval**, **AccessReqAc** and **DelayAccessReqUponAccess**) to the MultiUserScheduler to allow a wifi AP to coordinate UL MU transmissions even without DL traffic.
* `(wifi) WifiNetDevice` has a new **Phys** attribute, which is primarily intended to select a specific PHY object of an 11be multi-link device when using path names.
* (wifi) `Txop` class has new attributes (**MinCws**, **MaxCws**, **Aifsns** and **TxopLimits**) to set minimum CW, maximum CW, AIFSN and TXOP limit for all the links of a multi-link device.
* (wifi) `WifiPhyListener::NotifyMaybeCcaBusyStart` has been renamed to `WifiPhyListener::NotifyCcaBusyStart` and has two additional parameters: the channel type that indicates for which subchannel the CCA-BUSY is reported and a vector of CCA-BUSY durations for each 20 MHz subchannel. A duration of zero indicates CCA is IDLE, and the vector of CCA-BUSY durations is not empty if the PHY supports 802.11ax and the operational channel width is larger than 20 MHz.
* (wifi) Added a new attribute **CcaSensitivity** in WifiPhy for configuring the threshold that corresponds to the minimum received power of a PPDU, that occupies the primary channel, should have to report a CCA-BUSY indication.
* (wifi) Added a new attribute **SecondaryCcaSensitivityThresholds** in VhtConfiguration for configuring the thresholds that corresponds to the minimum received power of a PPDU, that does not occupy the primary 20 MHz channel, should have to report a CCA-BUSY indication. This is made of a tuple, where the first threshold is used for 20 MHz PPDUs, the second one is used for 40 MHz PPDUs and the third one is used for 80 MHz PPDUs.
* (wifi) Added two new trace sources to `StaWifiMac`: **LinkSetupCompleted**, which is fired when a link is setup in the context of an 11be ML setup, and **LinkSetupCanceled**, which is fired when the setup of a link is terminated. Both sources provide the ID of the setup link and the MAC address of the corresponding AP.

### Changes to existing API

* (lr-wpan) Replace **LrWpanMac** Tx Queue and Ind Tx Queue pointers for smart pointers.
* (lr-wpan) Adds supporting structures used by **LrWpanMac** (PAN descriptor, Command Payload Header, Capability Field).
* (lr-wpan) Add supporting association structures: parameters, callbacks and the pending transaction list to **LrWpanMac**.
* (wifi) The **TxopTrace** trace source of wifi `QosTxop` now has an additional argument (the third one) indicating the ID of the link the TXOP refers to (for non-MLDs, this value is zero).
* (wifi) The maximum allowed channel width (in MHz) for a data transmission is passed to the **GetDataTxVector** method of the `WifiRemoteStationManager`.
* (wifi) The **WifiMacQueueItem** class has been renamed as **WifiMpdu**.
* (wifi) The **Assoc** and **DeAssoc** trace sources of `StaWifiMac` provide the AP MLD address in case (de)association takes place between a non-AP MLD and an AP MLD.

### Changes to build system

* Replaced the Pybindgen python bindings framework with Cppyy.
* Enabled precompiled headers (`NS3_PRECOMPILE_HEADERS`) by default when CCache is found.
* Added the `./ns3 show targets` option to list buildable/runnable targets.
* Added the `./ns3 show (all)` option to list a summary of the current settings.
* Replaced `./ns3 --check-config` with `./ns3 show config`.
* Replaced `./ns3 --check-profile` with `./ns3 show profile`.
* Replaced `./ns3 --check-version` with `./ns3 show version`.
* Added the `build_exec` macro to declare new executables.
* Replaced Python-based .ns3rc with a CMake-based version.
* Deprecated .ns3rc files will be updated to the new CMake-based format and a backup will be placed alongside it.
* Added the `./ns3 configure --filter-module-examples-and-tests='module1;module2'` option, which can be used to filter out examples and tests that do not use the listed modules.
* Deprecated symlinks in the build/ directory in favor of stub headers.
* Added support for faster linkers `lld` and `mold`. These will be used if found. The order of priority is: `mold` > `lld` > default linker.
* Added support for Windows using the Msys2/MinGW64 toolchain (supports both Unix-like Bash shell shipped with Msys2 and native shells such as CMD and PowerShell).
* Added new `./ns3 run` options for profilers: `--memray` and `--heaptrack` for memory profiling of Python scripts and C++ programs, respectively, and `--perf` for performance profiling on Linux.

### Changed behavior

* (internet) IPv6 Router Solicitations (RS) are now retransmitted up to 4 times, following RFC 5779.
* (lr-wpan) **LrWpanPhy** now change to TRX_OFF after a CSMA-CA failure when the RxOnWhenIdle flag is set to false in the **LrWpanMac**.
* (lr-wpan) Pan Id compression is now possible in **LrWpanMac** when transmitting data frames. i.e. When src and dst pan ID are the same, only one PanId is used, making the MAC header 2 bytes smaller. See IEEE 802.15.4-2006 (7.5.6.1).
* (lte) Support for four types of UE handover failure are now modeled:
  * A HO failure is triggered if eNB cannot allocate non-contention-based preamble.
  * Handover joining timeout is now handled.
  * Handover leaving timeout is now handled.
  * Upon RACH failure during HO, the UE will perform cell selection again.
* (network) `Mac(8|16|48|64)Address` address allocation pool is now reset between consecutive runs.
* (propagation) The O2I Low/High Building Penetration Losses will add losses in the pathloss calculation when buildings are present and a UE results to be in O2I state. In order to not consider these losses, they can be disabled by setting BuildingPenetrationLossesEnabled to false.
* (wifi) The **Channel** attribute of `WifiNetDevice` is deprecated because it became ambiguous with the introduction of multiple links per device. The **Channel** attribute of `WifiPhy` can be used instead.

## Changes from ns-3.36 to ns-3.36.1

### New API

None.

### Changes to existing API

* The PTHREAD-dependent classes (mutex, thread and condition variables) were removed and replaced with C++ STL libraries. The API of the STL libraries is very similar to the equivalent ns-3 classes. The main API differences are as follows:
  * `ns-3::SystemMutex` should be refactored to `std::mutex`.
  * `ns-3::CriticalSection cs (m_mutex)` should be refactored to `std::unique_lock lock {m_mutex}`.
  * `ns-3::SystemThread` should be refactored to `std::thread`, which, unlike SystemThread, starts the thread immediately.
  * `ns-3::SystemCondition` should be refactored to `std::condition_variable`, which relies on a companion `std::mutex`.
* The macro for optionally including sqlite3-dependent code has been changed from STATS_HAVE_SQLITE3 to HAVE_SQLITE3, and is now defined globally.

### Changes to build system

The build system API has not changed since ns-3.36.  Several bugs were fixed and behavioral improvements were made; see the RELEASE_NOTES for details.

### Changed behavior

Apart from the bugs fixed (listed in the RELEASE_NOTES), the simulation model behavior should not have changed since ns-3.36.

## Changes from ns-3.35 to ns-3.36

### New API

* The helpers of the NetDevices supporting flow control (`PointToPointHelper`, `CsmaHelper`, `SimpleNetDeviceHelper`, `WifiHelper`) now provide a `DisableFlowControl` method to disable flow control. If flow control is disabled, the Traffic Control layer forwards packets down to the NetDevice even if there is no room for them in the NetDevice queue(s)
* Added a new trace source `TcDrop` in `TrafficControlLayer` for tracing packets that have been dropped because no queue disc is installed on the device, the device supports flow control and the device queue is full.
* Added a new class `PhasedArraySpectrumPropagationLossModel`, and its `DoCalcRxPowerSpectralDensity` function has two additional parameters: TX and RX antenna arrays. Should be inherited by models that need to know antenna arrays in order to calculate RX PSD.
* It is now possible to detach a `SpectrumPhy` object from a `SpectrumChannel` by calling `SpectrumChannel::RemoveRx ()`.
* `PhasedArrayModel` has a new function GetId that returns a unique ID of each `PhasedArrayModel` instance.

### Changes to existing API

* Support for Network Simulation Cradle (NSC) TCP has been removed.
* Support for `PlanetLabFdNetDeviceHelper` has been removed.
* `ThreeGppSpectrumPropagationLossModel` now inherits `PhasedArraySpectrumPropagationLossModel`. The modules that use `ThreeGppSpectrumPropagationLossModel` should implement `SpectrumPhy::GetAntenna` that will return the instance of `PhasedArrayModel`.
* `AddDevice` function is removed from `ThreeGppSpectrumPropagationLossModel` to support multiple arrays per device.
* `SpectrumPhy` function `GetRxAntenna` is renamed to `GetAntenna`, and its return value is changed to `Ptr<Object>` instead of `Ptr<AntennaModel>` to support also `PhasedArrayModel` type of antenna.
* `vScatt` attribute moved from `ThreeGppSpectrumPropagationLossModel` to `ThreeGppChannelModel`.
* `ChannelCondition::IsEqual` now has LOS and O2I parameters instead of a pointer to `ChannelCondition`.
* `TcpWestwood::EstimatedBW` trace source changed from `TracedValueCallback::Double` to `TracedValueCallback::DataRate`.
* The API for making changes to channel number, band, standard, and primary channel has been changed to use a new `ChannelSettings` attribute.

### Changes to build system

* The Waf build system has been replaced by CMake and a Python program called `ns3` that provides a Waf-like API.
* g++ version 8 is now the minimum g++ compiler version supported.
* The default build profile has been changed from `debug` to a new `default`.  Two key differences are that the new default has optimizations enabled (`-O2` vs. previous `-O0`), and the `-Werror` flag is disabled.  Select the `debug` profile to disable optimizations and enable warnings as errors.

### Changed behavior

* Wi-Fi: The default Wi-Fi standard is changed from 802.11a to 802.11ax, and the default rate control is changed from `ArfWifiManager` to `IdealWifiManager`.
* Wi-Fi: EDCAFs (QosTxop objects) are no longer installed on non-QoS STAs and DCF (Txop object) is no longer installed on QoS STAs.
* Wi-Fi: Management frames (Probe Request/Response, Association Request/Response) are sent by QoS STAs according to the 802.11 specs.
* The `Frequency`, `ChannelNumber`, `ChannelWidth` and `Primary20MHzIndex` attributes of `WifiPhy` can now only be used to get the corresponding values. Channel settings can be now configured through the `ChannelSettings` attribute. See the wifi model documentation for information on how to set this new attribute.
* UE handover now works with and without enabled CA (carrier aggregation) in inter-eNB, intra-eNB, inter-frequency and intra-frequency scenarios. Previously only inter-eNB intra-frequency handover was supported and only in non-CA scenarios.
* NixVectorRouting: `NixVectorRouting` can now better cope with topology changes. In-flight packets are not anymore causing crashes, and the path is dynamically rebuilt by intermediate routers (this happens only to packets in-flight during the topology change).
* Mesh (Wi-Fi) forwarding hops now have a configurable random variable-based forwarding delay model, with a default mean of 350 us.

## Changes from ns-3.34 to ns-3.35

### New API

* In class `Ipv6Header`, new functions `SetSource ()`, `SetDestination ()`, `GetSource ()` and `GetDestination ()` are added, consistent with `Ipv4Header`. The existing functions had `Address` suffix in each of the function names, and are are deprecated now.
* In class `Ipv4InterfaceAddress`, new functions `SetAddress ()` and `GetAddress ()` are added, corresponding to `SetLocal ()` and `GetLocal ()` respectively. This is done to keep consistency with `Ipv4InterfaceAddress`.
* With the new support for IPv6 Nix-Vector routing, we have all the new APIs corresponding to IPv4 Nix-Vector routing. Specific to the user, there is an `Ipv6NixVectorHelper` class which can be set in the `InternetStackHelper`, and works similar to `Ipv4NixVectorHelper`.
* In class `Ipv4InterfaceAddress`, a new function `IsInSameSubnet ()` is added to check if both the IPv4 addresses are in the same subnet. Also, it is consistent with `Ipv6InterfaceAddress::IsInSameSubnet ()`.
* In class `ConfigStore`, a new Attribute `SaveDeprecated` allows to not save DEPRECATED Attributes. The default value is `false` (save DEPRECATED Attributes).
* In class `TracedCallback`, a new function `IsEmpty` allows to know if the TracedCallback will call any callback.
* A new specialization of `std::hash` for `Ptr` allows one to use Ptrs as keys in `unordered_map` and `unordered_set` containers.
* A new `GroupMobilityHelper` mobility helper has been added to ease the configuration of group mobility (a form of hierarchical mobility in which multiple child mobility models move with reference to an underlying parent mobility model). New example programs and animation scripts are also added to both the buildings and mobility modules.

### Changes to existing API

* In class `Ipv6Header`, the functions `SetSourceAddress ()`, `SetDestinationAddress ()`, `GetSourceAddress ()` and `GetDestinationAddress ()` are deprecated. New corresponding functions are added by removing the `Address` suffix. This change is made for having consistency with `Ipv4Header`.
* `ipv4-nix-vector-helper.h` and `ipv4-nix-vector-routing.h` have been deprecated in favour of `nix-vector-helper.h` and `nix-vector-routing.h` respectively.

### Changes to build system

* The default C++ standard is now C++17.
* The minimum compiler versions have been raised to g++-7 and clang-10 (Linux) and Xcode 11 (macOS).

### Changed behavior

* Nix-Vector routing supports topologies with multiple WiFi networks using the same WiFi channel object.
* ConfigStore no longer saves OBSOLETE attributes.
* The `Ipv4L3Protocol` Duplicate detection now accounts for transmitted packets, so a transmitting multicast node will not forward its own packets.
* Wi-Fi: A-MSDU aggregation now implies that constituent MSDUs are immediately dequeued from the EDCA queue and replaced by an MPDU containing the A-MSDU. Thus, aggregating N MSDUs triggers N dequeue operations and 1 enqueue operation on the EDCA queue.
* Wi-Fi: MPDUs being passed to the PHY layer for transmission are not dequeued, but are kept in the EDCA queue until they are acknowledged or discarded. Consequently, the BlockAckManager retransmit queue has been removed.

## Changes from ns-3.33 to ns-3.34

### New features and API

* Support for Wi-Fi **802.11ax downlink and uplink OFDMA**, including multi-user OFDMA and a **round-robin multi-user scheduler**.
* `FqCobalt` queue disc with L4S features and set associative hash.
* `FqPIE` queue disc with L4S mode
* `ThompsonSamplingWifiManager` Wi-Fi rate control algorithm.
* New `PhasedArrayModel`, providing a flexible interface for modeling a number of Phase Antenna Array (PAA) models.
* Added the ability to configure the **Wi-Fi primary 20 MHz channel** for 802.11 devices operating on channels of width greater than 20 MHz.
* A **TCP BBRv1** congestion control model.
* **Improved support for bit fields** in header serialization/deserialization.
* Support for **IPv6 stateless address auto-configuration (SLAAC)**.

### Changes to existing API

* The `WifiAckPolicySelector` class has been replaced by the `WifiAckManager` class. Correspondingly, the ConstantWifiAckPolicySelector has been replaced by the WifiDefaultAckManager class. A new WifiProtectionManager abstract base class and WifiDefaultProtectionManager concrete class have been added to implement different protection policies.
* The class `ThreeGppAntennaArrayModel` has been replaced by `UniformPlanarArray`, extending the PhasedArrayModel interface.
* The **`Angles` struct** is now a class, with robust setters and getters (public struct variables `phi` and `theta` are now private class variables `m_azimuth` and `m_inclination`), overloaded `operator<<` and `operator>>` and a number of utilities.
* `AntennaModel` child classes have been extended to produce 3D radiation patterns. Attributes such as Beamwidth have thus been separated into Vertical/HorizontalBeamwidth.
* The attribute `UseVhtOnly` in `MinstrelHtWifiManager` has been replaced by a new attribute called `UseLatestAmendmentOnly`.
* The wifi module has **removed HT Greenfield support, Holland (802.11a-like) PHY configuration, and Point Coordination Function (PCF)**
* The wifi ErrorRateModel API has been extended to support **link-to-system models**.
* **Nix-Vector routing** supports multiple interface addresses and can print out routing paths.
* The `TxOkHeader` and `TxErrHeader` trace sources of `RegularWifiMac` have been obsoleted and replaced by trace sources that better capture the result of a transmission: `AckedMpdu` (fired when an MPDU is successfully acknowledged, via either a Normal Ack or a Block Ack), `NAckedMpdu` (fired when an MPDU is negatively acknowledged via a Block Ack), `DroppedMpdu` (fired when an MPDU is dropped), `MpduResponseTimeout` (fired when a CTS is missing after an RTS or a Normal Ack is missing after an MPDU) and `PsduResponseTimeout` (fired when a BlockAck is missing after an A-MPDU or a BlockAckReq).

### Changes to build system

* The handling of **Boost library/header dependencies** has been improved.

### Changed behavior

* The default **TCP congestion control** has been changed from NewReno to CUBIC.
* The **PHY layer of the wifi module** has been refactored: the amendment-specific logic has been ported to `PhyEntity` classes and `WifiPpdu` classes.
* The **MAC layer of the wifi module** has been refactored. The MacLow class has been replaced by a hierarchy of FrameExchangeManager classes, each adding support for the frame exchange sequences introduced by a given amendment.
* The **wifi BCC AWGN error rate tables** have been aligned with the ones provided by MATLAB and users may note a few dB difference when using BCC at high SNR and high MCS.
* **`ThreeGppChannelModel` has been fixed**: cluster and sub-cluster angles could have been generated with inclination angles outside the inclination range `[0, pi]`, and have now been constrained to the correct range.
* The **LTE RLC Acknowledged Mode (AM) transmit buffer** is now limited by default to a size of (`1024 * 10`) bytes. Configuration of unlimited behavior can still be made by passing the value of zero to the new attribute `MaxTxBufferSize`.
* A **non-AP MLD loses association** when receiving no beacon an any link link for an interval of duration equal to the maximum number of missed beacons times the interval between two consecutive Beacon frames.

## Changes from ns-3.32 to ns-3.33

### New API

* A model for **TCP CUBIC** (RFC 8312) has been added.
* New **channel models based on 3GPP TR 37.885** have been added to support vehicular simulations.
* `Time::RoundTo (unit)` allows time to be rounded to the nearest integer multiple of unit
* `UdpClient` now can report both transmitted and received bytes.
* A new `MPI Enable()` variant was introduced that takes a user-supplied `MPI_Communicator`, allowing for partitioning of the MPI processes.
* A `Length` class has been introduced to allow users to replace the use of raw numbers (ints, doubles) that have implicit lengths with a class that represents lengths with an explicit unit.
* A flexible `CsvReader` class has been introduced to allow users to read in csv- or tab-delimited data.
* The `ListPositionAllocator` can now input positions from a csv file.
* A new trace source for DCTCP alpha value has been added to `TcpDctcp`.
* A new `TableBasedErrorRateModel` has been added for Wi-Fi, and the default values are aligned with link-simulation results from MATLAB WLAN Toolbox and IEEE 802.11 TGn.
* A new `LdpcSupported` attribute has been added for Wi-Fi in `HtConfiguration`, in order to select LDPC FEC encoding instead of the default BCC FEC encoding.

### Changes to existing API

* The signature of `WifiPhy::PsduTxBeginCallback` and `WifiPhy::PhyTxPsduBegin` have been changed to take a map of PSDUs instead of a single PSDU in order to support multi-users (MU) transmissions.
* The wifi trace `WifiPhy::PhyRxBegin` has been extended to report the received power for every band.
* The wifi trace `WifiPhy::PhyRxBegin` has been extended to report the received power for every band.
* New attributes `SpectrumWifiPhy::TxMaskInnerBandMinimumRejection`, `SpectrumWifiPhy::TxMaskOuterBandMinimumRejection` and `SpectrumWifiPhy::TxMaskOuterBandMaximumRejection` have been added to configure the OFDM transmit masks.

### Changes to build system

* Waf has been upgraded to git development version waf-2.0.21-6-g60e3f5f4

### Changed behavior

* The **default Wi-Fi ErrorRateModel** for the 802.11n/ac/ax standards has been changed from the NistErrorRateModel to a new TableBasedErrorRateModel. Users may experience a shift in Wi-Fi link range due to the new default error model, as **the new model is more optimistic** (the PER for a given MCS will degrade at a lower SNR value). The Wi-Fi module documentation provides plots that compare the performance of the NIST and new table-based model.
* The default value of the `BerThreshold` attribute in `IdealWifiManager` was changed from 1e-5 to 1e-6, so as to correct behavior with high order MCS.
* **Time values that are created from an `int64x64_t` value** are now rounded to the nearest integer multiple of the unit, rather than truncated. Issue #265 in the GitLab.com tracker describes the behavior that was fixed. Some Time values that rely on this conversion may have changed due to this fix.
* TCP now implements the Linux-like **congestion window reduced (CWR)** state when explicit congestion notification (ECN) is enabled.
* `TcpDctcp` now inherits from `TcpLinuxReno`, making its congestion avoidance track more closely to that of Linux.

## Changes from ns-3.31 to ns-3.32

### New API

* A new TCP congestion control, `TcpLinuxReno`, has been added.
* Added, to **PIE queue disc**, **queue delay calculation using timestamp** feature (Linux default behavior), **cap drop adjustment** feature (Section 5.5 of RFC 8033), **ECN** (Section 5.1 of RFC 8033) and **derandomization** feature (Section 5.4 of RFC 8033).
* Added **L4S Mode** to FqCoDel and CoDel queue discs
* A model for **dynamic pacing** has been added to TCP.
* Added **Active/Inactive feature** to PIE queue disc
* Added **netmap** and **DPDK** emulation device variants
* Added capability to configure **STL pair and containers as attributes**
* Added **CartesianToGeographic** coordinate conversion capability
* Added **LollipopCounter**, a sequence number counter type
* Added **6 GHz band** support for Wi-Fi 802.11ax

### Changes to existing API

* The `Sifs`, `Slot` and `Pifs` attributes have been moved from `WifiMac` to `WifiPhy` to better reflect that they are PHY characteristics, to decouple the MAC configuration from the PHY configuration and to ease the support for future standards.
* The Histogram class was moved from the flow-monitor module to the stats module to make it more easily accessed. If you previously used Histogram by by including flow-monitor.h you will need to change that to stats-module.h.
* The `WifiHelper::SetStandard (WifiPhyStandard standard)` method no longer takes a WifiPhyStandard enum, but instead takes a similarly named WifiStandard enum. If before you specified a value such as `WIFI_PHY_STANDARD_xxx`, now you must specify `WIFI_STANDARD_xxx`.
* The `YansWifiPhyHelper::Default` and `SpectrumWifiPhyHelper::Default` methods have been removed; the default constructors may instead by used.
* **PIE** queue disc now uses `Timestamp` for queue delay calculation as default instead of **Dequeue Rate Estimator**

### Changes to build system

* Added `--enable-asserts` and `--enable-logs` to waf configure, to selectively enable asserts and/or logs in release and optimized builds.
* A build version reporting system has been added by extracting data from the local git repository (or a standalone file if a git repository is not present).
* Added support for EditorConfig

### Changed behavior

* Support for **RIFS** has been dropped from wifi. RIFS has been obsoleted by the 802.11 standard and support for it was not implemented according to the standard.
* The default loss recovery algorithm for TCP has been changed from Classic Recovery to Proportional Rate Reduction (PRR).
* The behavior of `TcpPrrRecovery` algorithm was aligned to that of Linux.
* **PIE** queue disc now uses `Timestamp` for queue delay calculation as default instead of **Dequeue Rate Estimator**
* TCP pacing, when enabled, now adjusts the rate dynamically based on the window size, rather than just enforcing a constant rate.
* WifiPhy forwards up MPDUs from an A-MPDU under reception as long as they arrive at the PHY, instead of forwarding up the whole A-MPDU once its reception is completed.
* The ns-3 TCP model was changed to set the initial congestion window to 10 segments instead of 1 segment (to align with default Linux configuration).

## Changes from ns-3.30 to ns-3.31

### New API

* A **TCP DCTCP** model has been added.
* **3GPP TR 38.901** pathloss, channel condition, antenna array, and fast fading models have been added.
* New `...FailSafe ()` variants of the `Config` and `Config::MatchContainer` functions which set Attributes or connect TraceSources. These all return a boolean indicating if any attributes could be set (or trace sources connected). These are useful if you are not sure that the requested objects exist, for example in AnimationInterface.
* New attributes for `Ipv4L3Protocol` have been added to enable RFC 6621-based duplicate packet detection (DPD) (`EnableDuplicatePacketDetection`) and to control the cache expiration time (`DuplicateExpire`).
* `MakeConsistent` method of `BuildingsHelper` class is deprecated and moved to `MobilityBuildingInfo` class. `DoInitialize` method of the `MobilityBuildingInfo` class would be responsible for making the mobility model of a node consistent at the beginning of a simulation. Therefore, there is no need for an explicit call to `MakeConsistent` in a simulation script.
* The `IsInside` method of `MobilityBuildingInfo` class is extended to make the mobility model of a moving node consistent.
* The `IsOutside` method of `MobilityBuildingInfo` class is deprecated. The `IsInside` method should be use to check the position of a node.
* A new abstract base class, `WifiAckPolicySelector`, is introduced to implement different techniques for selecting the acknowledgment policy for PSDUs containing QoS Data frames. Wifi, mesh and wave helpers provide a SetAckPolicySelectorForAc method to configure a specific ack policy selector for a given Access Category.
* The default ack policy selector is named `ConstantWifiAckPolicySelector`, which allows to choose between Block Ack policy and Implicit Block Ack Request policy and allows to request an acknowledgment after a configurable number of MPDUs have been transmitted.
* The `MaxSize` attribute is removed from the `QueueBase` base class and moved to subclasses. A new MaxSize attribute is therefore added to the DropTailQueue class, while the MaxQueueSize attribute of the WifiMacQueue class is renamed as MaxSize for API consistency.
* Two new **Application sequence number and timestamp** variants have been added, to support packet delivery tracing.
  * A new sequence and timestamp header variant for applications has been added. The `SeqTsEchoHeader` contains an additional timestamp field for use in echoing a timestamp back to a sender.
  * TCP-based applications (OnOffApplication, BulkSendApplication, and PacketSink) support a new header, `SeqTsSizeHeader`, to convey sequence number, timestamp, and size data. Use is controlled by the `EnableSeqTsSizeHeader` attribute.
* Added a new trace source `PhyRxPayloadBegin` in WifiPhy for tracing begin of PSDU reception.
* Added the class `RandomWalk2dOutdoorMobilityModel` that models a random walk which does not enter any building.
* Added support for the **Cake set-associative hash** in the FqCoDel queue disc
* Added support for **ECN marking for CoDel and FqCoDel** queue discs

### Changes to existing API

* The API for **enabling and disabling ECN** in TCP sockets has been refactored.
* The **LTE HARQ** related methods in LteEnbPhy and LteUePhy have been renamed, and the LteHelper updated.
* Previously the `Config::Connect` and `Config::Set` families of functions would fail silently if the attribute or trace source didn't exist on the path given (typically due to spelling errors). Now those functions will throw a fatal error. If you need the old behavior use the new `...FailSafe ()` variants.
* The internal TCP API for `TcpCongestionOps` has been extended to support the `CongControl` method to allow for delivery rate estimation feedback to the congestion control mechanism.
* Functions `LteEnbPhy::ReceiveUlHarqFeedback` and `LteUePhy::ReceiveLteDlHarqFeedback` are renamed to `LteEnbPhy::ReportUlHarqFeedback` and `LteUePhy::EnqueueDlHarqFeedback`, respectively to avoid confusion about their functionality. `LteHelper` is updated accordingly.
* Now on, instead of `uint8_t`, `uint16_t` would be used to store a bandwidth value in LTE.
* The preferred way to declare instances of `CommandLine` is now through a macro: `COMMANDLINE (cmd)`. This enables us to add the `CommandLine::Usage()` message to the Doxygen for the program.
* New `...FailSafe ()` variants of the `Config` is used to connect PDCP TraceSources of eNB and UE in `RadioBearerStatsConnector` class. It is required for the simulations using RLC SM where PDCP objects are not created for data radio bearers.
* `T310` timer in `LteUeRrc` class is stopped if the UE receives `RRCConnectionReconfiguration` including the `mobilityControlInfo`. This change is introduced following the 3GPP standard TS36331 sec 5.3.5.4.
* The wifi `High Latency tags` have been removed. The only rate manager (Onoe) that was making use of them has been refactored.
* The wifi `MIMO diversity model` has been changed to better fit with MRC theory for AWGN channels when STBC is not used (since STBC is currently not supported).
* The `BuildingsHelper::MakeMobilityModelConsistent()` method is deprecated in favor of MobilityBuildingInfo::MakeConsistent
* The `MobilityBuildingInfo::IsOutdoor ()` method is deprecated; use the result of IsIndoor() method instead
* IsEqual() methods of class `Ipv4Address`, `Ipv4Mask`, `Ipv6Address`, and `Ipv6Prefix` are deprecated.
* The API around the **wifi Txop class** was refactored.

### Changes to build system

* The `--lcov-report` option to Waf was fixed, and a new `--lcov-zerocounters` option was added to improve support for lcov.
* Python bindings were enabled for `netanim`.

### Changed behavior

* The `EmpiricalRandomVariable` no longer linearly interpolates between values by default, but instead will default to treating the CDF as a histogram and return one of the specific inputs. The previous interpolation mode can be configured by an attribute.
* (as reported above) previously the `Config::Connect` and `Config::Set` families of functions would fail silently if the attribute or trace source didn't exist on the path given (typically due to spelling errors). Now those functions will throw a fatal error. If you need the old behavior use the new `...FailSafe ()` variants.
* Attempting to deserialize an enum name which wasn't registered with `MakeEnumChecker` now causes a fatal error, rather failing silently. (This can be triggered by setting an enum Attribute from a StringValue.)
* As a result of the above API changes in `MobilityBuildingInfo` and `BuildingsHelper` classes, a building aware pathloss models, e.g., `HybridBuildingsPropagationLossModel` is now able to accurately compute the pathloss for a node moving in and out of buildings in a simulation. See [issue 80](https://gitlab.com/nsnam/ns-3-dev/issues/80) for discussion.
* The implementation of the **Wi-Fi channel access** functions has been improved to make them more conformant to the IEEE 802.11-2016 standard. Concerning the DCF, the backoff procedure is no longer invoked when a packet is queued for transmission and the medium has not been idle for a DIFS, but it is invoked if the medium is busy or does not remain idle for a DIFS after the packet has been queued. Concerning the EDCAF, transmissions are now correctly aligned at slot boundaries.
* Various wifi physical layer behavior around channel occupancy calculation, phy state calculation, and handling different channel widths has been updated.

## Changes from ns-3.29 to ns-3.30

### New API

* Added the attribute `Release` to the class `EpsBearer`, to select the release (e.g., release 15)
* The attributes `RegularWifiMac::HtSupported`, `RegularWifiMac::VhtSupported`, `RegularWifiMac::HeSupported`, `RegularWifiMac::RifsSupported`, `WifiPhy::ShortGuardEnabled`, `WifiPhy::GuardInterval` and `WifiPhy::GreenfieldEnabled` have been deprecated. Instead, it is advised to use `WifiNetDevice::HtConfiguration`, `WifiNetDevice::VhtConfiguration` and `WifiNetDevice::HeConfiguration`.
* The attributes `{Ht,Vht,He}Configuration::{Vo,Vi,Be,Bk}MaxAmsduSize` and `{Ht,Vht,He}Configuration::{Vo,Vi,Be,Bk}MaxAmpduSize` have been removed. Instead, it is necessary to use `RegularWifiMac::{VO,VI,BE,BK}_MaxAmsduSize` and `RegularWifiMac::{VO,VI,BE,BK}_MaxAmpduSize`.
* A new attribute `WifiPhy::PostReceptionErrorModel` has been added to force specific packet drops.
* A new attribute `WifiPhy::PreambleDetectionModel` has been added to decide whether PHY preambles are successfully detected.
* New attributes `QosTxop::AddBaResponseTimeout` and `QosTxop::FailedAddBaTimeout` have been added to set the timeout to wait for an ADDBA response after the ACK to the ADDBA request is received and to set the timeout after a failed BA agreement, respectively.
* A new attribute `QosTxop::UseExplicitBarAfterMissedBlockAck` has been added to specify whether explicit Block Ack Request should be sent upon missed Block Ack Response.
* Added a new trace source `EndOfHePreamble` in WifiPhy for tracing end of preamble (after training fields) for received 802.11ax packets.
* Added a new helper method to SpectrumWifiPhyHelper and YansWifiPhyHelper to set the **frame capture model**.
* Added a new helper method to SpectrumWifiPhyHelper and YansWifiPhyHelper to set the **preamble detection model**.
* Added a new helper method to WifiPhyHelper to disable the preamble detection model.
* Added a method to ObjectFactory to check whether a TypeId has been configured on the factory.
* Added a new helper method to WifiHelper to set the **802.11ax OBSS PD spatial reuse algorithm**.
* Added the **Cobalt queuing discipline**.
* Added `Simulator::GetEventCount ()` to return the number of events executed.
* Added `ShowProgress` object to display simulation progress statistics.
* Add option to disable explicit Block Ack Request when a Block Ack Response is missed.
* Add API to be able to tag a subset of bytes in an ns3::Packet.
* New LTE helper API has been added to allow users to configure LTE backhaul links with any link technology, not just point-to-point links.

### Changes to existing API

* Added the possibility of setting the z coordinate for many position-allocation classes: `GridPositionAllocator`, `RandomRectanglePositionAllocator`, `RandomDiscPositionAllocator`, `UniformDiscPositionAllocator`.
* The WifiPhy attribute `CcaMode1Threshold` has been renamed to `CcaEdThreshold`, and the WifiPhy attribute `EnergyDetectionThreshold` has been replaced by a new attribute called `RxSensitivity`.
* It is now possible to know the size of the SpectrumValue underlying std::vector, as well as accessing read-only every element of it.
* The `GetClosestSide` method of the Rectangle class returns the correct closest side also for positions outside the rectangle.
* The trace sources `BackoffTrace` and `CwTrace` were moved from class QosTxop to base class Txop, allowing these values to be traced for DCF operation. In addition, the trace signature for BackoffTrace was changed from TracedValue to TracedCallback (callback taking one argument instead of two). Most users of CwTrace for QosTxop configurations will not need to change existing programs, but users of BackoffTrace will need to adjust the callback signature to match.
* New trace sources, namely `DrbCreated`, `Srb1Created` and `DrbCreated` have been implemented in LteEnbRrc and LteUeRrc classes respectively. These new traces are used to improve the connection of the RLC and PDCP stats in the RadioBearerStatsConnector API.
* `TraceFadingLossModel` has been moved from lte to spectrum module.

### Changes to build system

* **ns-3 now only supports Python 3**. Use of Python 2 can be forced using the `--with-python` option provided to `./waf configure`, and may still work for many cases, but is no longer supported. Waf does not default to Python 3 but the ns-3 wscript will default the build to Python 3.
* Waf upgraded from 2.0.9 to 2.0.18.
* Options to run a program through Waf without invoking a project rebuild have been added. The command `./waf --run-no-build` parallels the behavior of `./waf --run` and, likewise, the command `./waf --pyrun-no-build` parallels the behavior of `./waf --pyrun`.

### Changed behavior

* The wifi ADDBA handshake process is now protected with the use of two timeouts who makes sure we do not end up in a blocked situation. If the handshake process is not established, packets that are in the queue are sent as normal MPDUs. Once handshake is successfully established, A-MPDUs can be transmitted.
* In the wifi module, the default value of the `Margin` attribute in SimpleFrameCaptureModel was changed from 10 to 5 dB.
* A `ThresholdPreambleDetectionModel` is added by default to the WifiPhy. Using default values, this model will discard frames that fall below either -82 dBm RSSI or below 4 dB SNR. Users may notice that weak wifi signals that were successfully received based on the error model alone (in previous ns-3 releases) are no longer received. Previous behavior can be obtained by lowering both threshold values or by removing the preamble detection model (via WifiPhyHelper::DisablePreambleDetectionModel()).
* The PHY model for Wi-Fi has been extended to handle reception of L-SIG and reception of non-legacy header differently.
* LTE/EPC model has been enhanced to allow the simulation user to test more realistic topologies related to the core network:

* SGW, PGW and MME are full nodes.
* There are P2P links between core network nodes.
* New S5 interface between SGW and PGW nodes based on GTPv2-C protocol.
* Allow simulations with multiple SGWs and PGWs.

* LTE eNB RRC is extended to support:

* S1 signalling with the core network is initiated after the RRC connection establishment procedure is finished.
* New `ATTACH_REQUEST` state to wait for finalization of the S1 signalling with the core network.
* New InitialContextSetupRequest primitive of the S1 SAP that is received by the eNB RRC when the S1 signalling from the core network is finished.

* A new buffer has been introduced in the LteEnbRrc class. This buffer will be used by a target eNB during handover to buffer the packets coming from a source eNB on X2 interface. The target eNB will buffer this data until it receives RRC Connection Reconfiguration Complete from a UE.
* The default qdisc installed on single-queue devices (such as PointToPoint, Csma and Simple) is now `FqCoDel` (instead of PfifoFast). On multi-queue devices (such as Wifi), the default root qdisc is now `Mq` with as many FqCoDel child qdiscs as the number of device queues. The new defaults are motivated by the willingness to align with the behavior of major Linux distributions and by the need to preserve the effectiveness of Wifi EDCA Functions in differentiating Access Categories (see issue #35).
* LTE RLC TM mode does not report anymore the layer-to-layer delay, as it misses (by standard) an header to which attach the timestamp tag. Users can switch to the PDCP layer delay measurements, which must be the same.
* Token Bank Fair Queue Scheduler (`ns3::FdTbfqFfMacScheduler`) will not anymore schedule a UE, which does not have any RBG left after removing the RBG from its allocation map if the computed TB size is greater than the "budget" computed in the scheduler.
* LTE module now supports the **Radio Link Failure (RLF)** functionality. This implementation introduced following key behavioral changes:
  * The UE RRC state will not remain in `CONNECTED_NORMALLY` state if the DL control channel SINR is below a set threshold.
  * The LTE RRC protocol APIs of UE i.e., LteUeRrcProtocolIdeal, LteUeRrcProtocolReal have been extended to send an ideal (i.e., using SAPs instead to transmitting over the air) UE context remove request to the eNB. Similarly, the eNB RRC protocol APIs, i.e, LteEnbRrcProtocolIdeal and LteEnbRrcProtocolReal have been extended to receive this ideal UE context remove request.
  * The UE will not synchronize to a cell whose RSRP is less than -140 dBm.
  * The non-contention based preambles during a handover are re-assigning to an UE only if it has not been assign to another UE (An UE can be using the preamble even after the expiryTime duration).
  * The RachConfigCommon structure in LteRrcSap API has been extended to include `TxFailParam`. This new field would enable an eNB to indicate how many times T300 timer can expire at the UE. Upon reaching this count, the UE aborts the connection establishment, and performs the cell selection again. See TS 36.331 5.3.3.6.
* The timer T300 in LteUeRrc class is now bounded by the standard min and max values defined in 3GPP TS 36.331.

## Changes from ns-3.28 to ns-3.29

### New API

* CommandLine can now handle non-option (positional) arguments.
* Added `CommandLine::Parse (const std::vector<std::string> args)`
* `NS_LOG_FUNCTION` can now log the contents of vectors
* A new position allocator has been added to the buildings module, allowing nodes to be placed outside of buildings defined in the scenario.
* The `Hash()` method has been added to the `QueueDiscItem` class to compute the hash of various fields of the packet header (depending on the packet type).
* Added a priority queue disc (`PrioQueueDisc`).
* Added 3GPP HTTP model
* Added TCP PRR as recovery algorithm
* Added a new trace source in `StaWifiMac` for tracing beacon arrivals
* Added a new helper method to `ApplicationContainer` to start applications with some jitter around the start time
* (network) Add a method to check whether a node with a given ID is within a `NodeContainer`.

### Changes to existing API

* TrafficControlHelper::Install now only includes root queue discs in the returned QueueDiscContainer.
* Recovery algorithms are now in a different class, instead of being tied to TcpSocketBase. Take a look to TcpRecoveryOps for more information.
* The Mode, MaxPackets and MaxBytes attributes of the Queue class, that had been deprecated in favor of the MaxSize attribute in ns-3.28, have now been removed and cannot be used anymore. Likewise, the methods to get/set the old attributes have been removed as well. Commands such as:

  ```cpp
  Config::SetDefault ("ns3::QueueBase::MaxPackets", UintegerValue (4));
  ```

  should now be written as:

  ```cpp
  Config::SetDefault ("ns3::QueueBase::MaxSize", QueueSizeValue (QueueSize (QueueSizeUnit::PACKETS, 4)));
  ```

  or with a string value with `b` (bytes) or `p` (packets) suffix, such as:

  ```cpp
  Config::SetDefault ("ns3::QueueBase::MaxSize", StringValue ("4p"));
  ```

* The Limit attribute of the PfifoFastQueueDisc class, that had been deprecated in favor of the MaxSize attribute in ns-3.28, has now been removed and cannot be used anymore. Likewise, the methods to get/set the old Limit attribute have been removed as well. The GetMaxSize/SetMaxSize methods of the base QueueDisc class must be used instead.
* The Mode, MaxPackets and MaxBytes attributes of the CoDelQueueDisc class, that had been deprecated in favor of the MaxSize attribute in ns-3.28, have now been removed and cannot be used anymore. Likewise, the methods to get/set the old attributes have been removed as well. The GetMaxSize/SetMaxSize methods of the base QueueDisc class must be used instead.
* The PacketLimit attribute of the FqCoDelQueueDisc class, that had been deprecated in favor of the MaxSize attribute in ns-3.28, has now been removed and cannot be used anymore. Likewise, the methods to get/set the old PacketLimit attribute have been removed as well. The GetMaxSize/SetMaxSize methods of the base QueueDisc class must be used instead.
* The Mode and QueueLimit attributes of the PieQueueDisc class, that had been deprecated in favor of the MaxSize attribute in ns-3.28, have now been removed and cannot be used anymore. Likewise, the methods to get/set the old attributes have been removed as well. The GetMaxSize/SetMaxSize methods of the base QueueDisc class must be used instead.
* The Mode and QueueLimit attributes of the RedQueueDisc class, that had been deprecated in favor of the MaxSize attribute in ns-3.28, have now been removed and cannot be used anymore. Likewise, the methods to get/set the old attributes have been removed as well. The GetMaxSize/SetMaxSize methods of the base QueueDisc class must be used instead.
* Several traffic generating applications have additional trace sources that export not only the transmitted or received packet but also the source and destination addresses.
* The returned type of `GetNDevices` methods in `Channel` and subclasses derived from it were changed from `uint32_t` to `std::size_t`. Likewise, the input parameter type of `GetDevice` in `Channel` and its subclasses were changed from `uint32_t` to `std::size_t`.
* Wifi classes `DcfManager`, `DcaTxop` and `EdcaTxopN` were renamed to `ChannelAccessManager`, `Txop` and `QosTxop`, respectively.
* `QueueDisc::DequeuePeeked` has been merged into `QueueDisc::Dequeue` and hence no longer exists.
* The `QueueDisc` base class now provides a default implementation of the `DoPeek` private method based on the `QueueDisc::PeekDequeue` method, which is now no longer available.
* The `QueueDisc::SojournTime` trace source is changed from a `TracedValue` to a `TracedCallback`; callbacks that hook this trace must provide one `ns3::Time` argument, not two.
* To avoid the code duplication in `SingleModelSpectrumChannel` and `MultiModelSpectrumChannel` classes, the attributes `MaxLossDb` and `PropagationLossModel`, and the traces `PathLoss` and `TxSigParams` are moved to the base class `SpectrumChannel`. Similarly, the functions `AddPropagationLossModel`, `AddSpectrumPropagationLossModel`, `SetPropagationDelayModel` and `GetSpectrumPropagationLossModel` are now defined in `SpectrumChannel` class. Moreover, the `TracedCallback` signature of `LossTracedCallback` has been updated from:

  ```cpp
  typedef void (*LossTracedCallback) (Ptr<SpectrumPhy> txPhy, Ptr<SpectrumPhy> rxPhy, double lossDb);
  ```

  To:

  ```cpp
  typedef void (*LossTracedCallback) (Ptr<const SpectrumPhy> txPhy, Ptr<const SpectrumPhy> rxPhy, double lossDb);
  ```

* For the sake of LTE module API consistency the IPV6 related functions AssignUeIpv6Address and GetUeDefaultGatewayAddress6 are now declared in EpcHelper base class. Thus, these functions are now declared as virtual in the child classes, i.e., EmuEpcHelper and PointToPointEpcHelper.

### Changes to build system

* Waf upgraded from 1.8.19 to 2.0.9, and ns-3 build scripts aligned to the new API.
* The `--no32bit-scan` argument is removed from Waf apiscan; generation of ILP32 bindings is now automated from the LP64 bindings.
* When using on newer compilers, new warnings may trigger build failures. The --disable-werror flag can be passed to Waf at configuration time to turn off the Werror behavior.
* GTK+3 libraries (including PyGObject, GooCanvas2) are needed for the Pyviz visualizer, replacing GTK+2 libraries.

### Changed behavior

* FqCoDelQueueDisc now computes the hash of the packet's 5-tuple to determine the flow the packet belongs to, unless a packet filter has been configured. The previous behavior is simply obtained by not configuring any packet filter. Consequently, the FqCoDelIpv{4,6}PacketFilter classes have been removed.
* ARP packets now pass through the traffic control layer, as in Linux.
* The maximum size UDP packet of the UdpClient application is no longer limited to 1500 bytes.
* The default values of the `MaxSlrc` and `FragmentationThreshold` attributes in WifiRemoteStationManager were changed from 7 to 4 and from 2346 to 65535, respectively.

## Changes from ns-3.27 to ns-3.28

### New API

* When deserializing Packet contents, `Header::Deserialize (Buffer::Iterator start)` and `Trailer::Deserialize (Buffer::Iterator start)` can not successfully deserialize variable-length headers and trailers. New variants of these methods that also include an `end` parameter are now provided.
* `Ipv[4,6]AddressGenerator` can now check if an address is allocated (`Ipv[4,6]AddressGenerator::IsAddressAllocated`) or a network has some allocated address (`Ipv[4,6]AddressGenerator::IsNetworkAllocated`).
* LTE UEs can now use IPv6 to send and receive traffic.
* UAN module now supports an IP stack.
* Class `TcpSocketBase` trace source `CongestionWindowInflated` shows the values with the in-recovery inflation and the post-recovery deflation.
* Added a FIFO queue disc (`FifoQueueDisc`) and the Token Bucket Filter (`TbfQueueDisc`).

### Changes to existing API

* Class `LrWpanMac` now supports extended addressing mode. Both `McpsDataRequest` and `PdDataIndication` methods will now use extended addressing if `McpsDataRequestParams::m_srcAddrMode` or `McpsDataRequestParams::m_dstAddrMode` are set to `EXT_ADDR`.
* Class `LteUeNetDevice` MAC address is now a 64-bit address and can be set during construction.
* Class `TcpSocketBase` trace source `CongestionWindow` shows the values without the in-recovery inflation and the post-recovery deflation; the old behavior has been moved to the new trace source `CongestionWindowInflated`.
* The Mode, MaxPackets and MaxBytes attributes of the Queue class have been deprecated in favor of the MaxSize attribute. Old attributes can still be used, but using them will be no longer possible in one of the next releases. The methods to get/set the old attributes will be removed as well.
* The attributes of the QueueDisc subclasses that separately determine the mode and the limit of the QueueDisc have been deprecated in favor of the single MaxSize attribute.
* The GetQueueSize method of some QueueDisc subclasses (e.g., RED) has been removed and replaced by the GetCurrentSize method of the QueueDisc base class.

### Changes to build system

* The C++ standard used during compilation (default std=c++11) can be now be changed via the CXXFLAGS variable.

### Changed behavior

* All Wi-Fi management frames are now transmitted using the lowest basic rate.
* The Wi-Fi spectrum model now takes into account adjacent channels through OFDM transmit spectrum masks.
* The CsmaNetDevice::PhyTxBeginTrace will trace all attempts to transmit, even those that result in drops. Previously, eventual channel drops were excluded from this trace.
* The TCP congestion window trace now does not report on window inflation during fast recovery phase because it is no longer internally maintained as an inflated value (a separate trace called CongestionWindowInflated can be used to recover the old trace behavior).

## Changes from ns-3.26 to ns-3.27

### New API

* Added `Vector{2,3}D.GetLength ()`.
* Overloaded `operator+` and `operator-` for `Vector{2,3}D`.
* Added iterator version of WifiHelper::Install() to install Wi-Fi devices on range of nodes.
* Added a new attribute in TcpSocketBase to track the advertised window.
* Included the model of **TCP Ledbat**.
* Included the TCP SACK-based loss recovery algorithm outlined in RFC 6675.
* Added **TCP SACK** and the **SACK emulation**. Added an Attribute to `TcpSocketBase` class, called `Sack`, to enable or disable the SACK option usage.
* In `src/wifi`, several changes were made to enable partial **802.11ax** High Efficiency (HE) support:
* A new standard value has been added that enables the new 11ax data rates.
* A new 11ax preamble has been added.
* A new attribute was added to configure the guard interval duration for High Efficiency (HE) PHY entities. This attribute can be set using the YansWifiPhyHelper.
* A new information element has been added: HeCapabilities. This information element is added to the MAC frame header if the node is a HE node. This HeCapabilities information element is used to advertise the HE capabilities of the node to other nodes in the network.
* A new class were added for the RRPAA WiFi rate control mechanism.
* Included carrier aggregation feature in LTE module

* LTE model is extended to support carrier aggregation feature according to 3GPP Release 10, for up to 5 component carriers.
* InstallSingleEnbDevice and InstallSingleUeDevice functions of LteHelper are now constructing LteEnbDevice and LteUeDevice according to CA architecture. Each device, UE and eNodeB contains an instance of component carrier manager, and may have several component carrier instances.
* SAP interfaces are extended to include CA message exchange functionality.
* RRC connection procedure is extended to allow RRC connection reconfiguration for the configuration of the secondary carriers.
* RRC measurement reporting is extended to allow measurement reporting from the secondary carriers.
* LTE traces are extended to include component carrier id.

* Function `PrintRoutingTable` has been extended to add an optional Time::Units parameter to specify the time units used on the report. The new parameter is optional and if not specified defaults to the previous behavior (Time::S).
* `TxopTrace`: new trace source exported by EdcaTxopN.
* A `GetDscpCounts` method is added to `Ipv4FlowClassifier` and `Ipv6FlowClassifier` which returns a vector of pairs (dscp,count), each of which indicates how many packets with the associated dscp value have been classified for a given flow.
* MqQueueDisc, a multi-queue aware queue disc modelled after the mq qdisc in Linux, has been introduced.
* Two new methods, `QueueDisc::DropBeforeEnqueue()` and `QueueDisc::DropAfterDequeue()` have been introduced to replace `QueueDisc::Drop()`. These new methods require the caller to specify the reason why a packet was dropped. Correspondingly, two new trace sources (`DropBeforeEnqueue` and `DropAfterDequeue`) have been added to the QueueDisc class, providing both the items that were dropped and the reason why they were dropped.
* Added `QueueDisc::GetStats()` which returns detailed statistics about the operations of a queue disc. Statistics can be accessed through the member variables of the returned object and by calling the `GetNDroppedPackets()`, `GetNDroppedBytes()`, `GetNMarkedPackets()` and `GetNMarkedBytes()` methods on the returned object. Such methods return the number of packets/bytes dropped/marked for the specified reason (passed as argument). Consequently:
  * A number of methods of the QueueDisc class have been removed: `GetTotalReceivedPackets()`, `GetTotalReceivedBytes()`, `GetTotalDroppedPackets()`, `GetTotalDroppedBytes()`, `GetTotalRequeuedPackets()`, `GetTotalRequeuedBytes()`.
  * The `Stats` struct and the `GetStats()` method of `RedQueueDisc` and `PieQueueDisc` have been removed and replaced by those of the QueueDisc base class.
  * The `GetDropOverLimit` and `GetDropCount` methods of `CoDelQueueDisc` have been removed. The values they returned can be obtained by calling, respectively, GetStats ().`GetNDroppedPackets (CoDelQueueDisc::OVERLIMIT_DROP)` and `GetStats ().GetNDroppedPackets (CoDelQueueDisc::TARGET_EXCEEDED_DROP`). The `DropCount` trace of `CoDelQueueDisc` has been removed as well. Packets dropped because the target is exceeded can be obtained through the new `DropAfterDequeue` trace of the QueueDisc class.
* The new `QueueDisc::Mark()` method has been introduced to allow subclasses to request to mark a packet. The caller must specify the reason why the packet must be marked. Correspondingly, a new trace source (`Mark`) has been added to the QueueDisc class, providing both the items that were marked and the reason why they were marked.
* A new trace source, `SojournTime`, is exported by the QueueDisc base class to provide the sojourn time of every packet dequeued from a queue disc. This has been made possible by adding a timestamp to QueueDiscItem objects, which can be set/get through the new `GetTimeStamp()` and `SetTimeStamp()` methods of the QueueDiscItem class. The `CoDel` queue disc now makes use of such feature of the base class, hence its Sojourn trace source and the CoDelTimestampTag class have been removed.

### Changes to existing API

* `ParetoRandomVariable` `Mean` attribute has been deprecated, the `Scale` Attribute have to be used instead. Changing the Mean attribute has no more an effect on the distribution. See the documentation for the relationship between Mean, Scale and Shape.
* The default logging timestamp precision has been changed from 6 digits to 9 digits, with a fixed format to ensure that 9 digits to the right of the decimal point are always printed. Previously, default C++ iostream precision and formatting was used.
* Abstract base class `WifiChannel` has been removed. As a result, a Channel type instead of a WifiChannel type is now exported by WifiNetDevice.
* The `GetPacketSize` method of `QueueItem` has been renamed `GetSize`
* The `DequeueAll` method of `Queue` has been renamed `Flush`
* The attributes `WifiPhy::TxAntennas` and `WifiPhy::RxAntennas`, and the related accessor methods, were replaced by `WifiPhy::MaxSupportedTxSpatialStreams` and `WifiPhy::MaxSupportedRxSpatialStreams`. A new attribute `WifiPhy::Antennas` was added to allow users to define the number of physical antennas on the device.
* Sockets do not receive anymore broadcast packets, unless they are bound to an `Any` address (0.0.0.0) or to a subnet-directed broadcast packet (e.g., x.y.z.0 for a /24 noterok). As in Linux, the following rules are now enforced:

  * A socket bound to 0.0.0.0 will receive everything.
  * A socket bound to x.y.z.0/24 will receive subnet-directed broadcast (x.y.z.255) and unicast packets.
  * A socket bound to x.y.z.w will only receive unicast packets.

    **Previously, a socket bound to an unicast address received also subnet-directed broadcast packets. This is not anymore possible**.
* You can now Bind as many socket as you want to an address/port, provided that they are bound to different NetDevices. Moreover, BindToNetDevice does not anymore call Bind. In other terms, Bind and BindToNetDevice can be called in any order. However, it is suggested to use BindToNetDevice _before_ Bind in order to avoid conflicts.

### Changes to build system

* The API scanning process for Python bindings now relies on CastXML, and only 64-bit scans are presently supported (Linux 64-bit systems). Generation of 32-bit scans is documented in the Python chapter of the ns-3 manual.
* Modules can now be located in the `contrib/` directory in addition to `src/`
* Behavior for running Python programs was aligned with that of C++ programs; the list of modules built is no longer printed out.

### Changed behavior

* `MultiModelSpectrumChannel` does not call StartRx for receivers that operate on subbands orthogonal to transmitter subbands. Models that depend on receiving signals with zero power spectral density from orthogonal bands may change their behavior. See [bug 2467](https://www.nsnam.org/bugzilla/show_bug.cgi?id=2467) for discussion.
* **Packet Tag objects** are no longer constrained to fit within 21 bytes; a maximum size is no longer enforced.
* The default value of the `TxGain` and `RxGain` attributes in WifiPhy was changed from 1 dB to 0 dB.
* The reported SNR by WifiPhy::MonitorSnifferRx did not include the RxNoiseFigure, but now does; see [bug 2783](https://www.nsnam.org/bugzilla/show_bug.cgi?id=2783) for discussion.
* `Queue` has been redesigned as a template class object, where the type parameter specifies the type of items to be stored in the queue. As a consequence:
  * Being a subclass of Queue, `DropTailQueue` is a template class as well.
  * Network devices such as SimpleNetDevice, PointToPointNetDevice and CsmaNetDevice use a queue of type `Queue<Packet>` to store the packets to transmit. The SetQueue method of their helpers, however, can still be invoked as, e.g., `SetQueue ("ns3::DropTailQueue")` instead of, e.g., `SetQueue ("ns3::DropTailQueue<Packet>")`.
  * The attributes `Mode`, `MaxPackets` and `MaxBytes` are now defined by the QueueBase class (which Queue is derived from).
* Queue discs that can operate both in packet mode and byte mode (Red, CoDel, Pie) define their own enum QueueDiscMode instead of using QueueBase::QueueMode.
* The CoDel, PIE and RED queue discs require that the size of the internal queue is the same as the queue disc limit (previously, it was allowed to be greater than or equal).
* The default value of the `EnableBeaconJitter` attribute in ApWifiMac was changed from false to true.
* The NormalClose() callback of a TcpSocket object used to fire upon leaving `TIME_WAIT` state (`2*MSL` after FINs have been exchanged). It now fires upon entering `TIME_WAIT` state. Timing of the callback for the other path to state CLOSED (through `LAST_ACK`) has not been changed.

## Changes from ns-3.25 to ns-3.26

### New API

* A `SocketPriorityTag` is introduced to carry the packet priority. Such a tag is added to packets by sockets that support this mechanism (UdpSocketImpl, TcpSocketBase and PacketSocket). The base class Socket has a new SetPriority method to set the socket priority. When the IPv4 protocol is used, the priority is set based on the ToS. See the Socket options section of the Network model for more information.
* A `WifiNetDevice::SelectQueue` method has been added to determine the user priority of an MSDU. This method is called by the traffic control layer before enqueuing a packet in the queue disc, if a queue disc is installed on the outgoing device, or passing a packet to the device, otherwise. The user priority is set to the three most significant bits of the DS field (TOS field in case of IPv4 and Traffic Class field in case of IPv6). The packet priority carried by the SocketPriorityTag is set to the user priority.
* The `PfifoFastQueueDisc` classifies packets into bands based on their priority. See the `pfifo_fast` queue disc section of the Traffic Control Layer model for more information.
* A new class `SpectrumWifiPhy` has been introduced that makes use of the Spectrum module. Its functionality and API is currently very similar to that of the `YansWifiPhy`, especially because it reuses the same `InterferenceHelper` and `ErrorModel` classes (for this release). Some example programs in the `examples/wireless/` directory, such as `wifi-spectrum-per-example.cc`, illustrate how the SpectrumWifiPhy class can be substituted for the default `YansWifiPhy` PHY model.
* We have added support for generating traces for the [DES Metrics](https://wilseypa.github.io/desMetrics) project. These can be enabled by adding `--enable-des-metrics` at configuration; you must also use `CommandLine` in your script. See the API docs for class `DesMetrics` for more details.
* The traffic control module now includes the `FQ-CoDel` and `PIE` queue disc models, and behavior corresponding to Linux `Byte Queue Limits (BQL)`.
* Several new TCP congestion control variants were introduced, including `TCP Vegas`, `Scalable`, `Veno`, `Illinois`, `Bic`, `YeAH`, and `H-TCP` congestion control algorithms.

### Changes to existing API

* `SocketAddressTag` was a long-standing approach to approximate the POSIX socket recvfrom behavior (i.e., to know the source address of a packet) without actually calling RecvFrom. Experience with this revealed that this option was difficult to use with tunnels (the new tag has to replace the old one). Moreover, there is no real need to create a new API when there is a an existing one (i.e., RecvFrom). As a consequence, SocketAddressTag has been completely removed from ns-3. Users can use RecvFrom (for UDP), GetPeerName (for TCP), or similar.
* `InetSockAddress` can now store a ToS value, which can be set through its SetTos method. The Bind and Connect methods of UDP (UdpSocketImpl) and TCP (TcpSocketBase) sockets set the socket ToS value to the value provided through the address input parameter (of type InetSockAddress). See the Socket options section of the Network model for more information.
* The `QosTag` is removed as it has been superseded by the SocketPriorityTag.
* The `Ipv4L3Protocol::DefaultTos` attribute is removed.
* The attributes `YansWifiPhy::Frequency`, `YansWifiPhy::ChannelNumber`, and `YansWifiPhy::ChannelWidth`, and the related accessor methods, were moved to base class `WifiPhy`. `YansWifiPhy::GetChannelFrequencyMhz()` was deleted. A new method `WifiPhy::DefineChannelNumber ()` was added to allow users to define relationships between channel number, standard, frequency, and channel width.
* The class `WifiSpectrumValueHelper` has been refactored; previously it was an abstract base class supporting the WifiSpectrumValue5MhzFactory spectrum model. It now contains various static member methods supporting the creation of power spectral densities with the granularity of a Wi-Fi OFDM subcarrier bandwidth. The class `WifiSpectrumValue5MhzFactory` and its API remain but it is not subclassed.
* A new Wifi method `InterferenceHelper::AddForeignSignal` has been introduced to support use of the SpectrumWifiPhy (so that non-Wi-Fi signals may be handled as noise power).
* A new Wifi attribute `Dcf::TxopLimit` has been introduced to add support for 802.11e TXOP.

### Changes to build system

* A new waf build option, `--check-config`, was added to allow users to print the current configuration summary, as appears at the end of `./waf configure`. See bug 2459 for discussion.
* The configure summary is now sorted, to make it easier to check the status of optional features.

### Changed behavior

This section is for behavioral changes to the models that were not due to a bug fix.

* The relationship between Wi-Fi channel number, frequency, channel width, and Wi-Fi standard has been revised (see bug 2412). Previously, ChannelNumber and Frequency were attributes of class YansWifiPhy, and the frequency was defined as the start of the band. Now, Frequency has been redefined to be the center frequency of the channel, and the underlying device relies on the pair of frequency and channel width to control behavior; the channel number and Wi-Fi standard are used as attributes to configure frequency and channel width. The wifi module documentation discusses this change and the new behavior.
* AODV now honors the TTL in RREQ/RREP and it uses a method compliant with [RFC 3561](http://www.ietf.org/rfc/rfc3561.txt). The node search radius is increased progressively. This could increase slightly the node search time, but it also decreases the network congestion.

## Changes from ns-3.24 to ns-3.25

### New API

* In `src/internet/test`, a new environment is created to test TCP properties.
* The `src/traffic-control` module has been added, with new API for adding and configuring queue discs and packet filters.
* Related to traffic control, a new interface has been added to the NetDevice to provide a queue interface to access device queue state and register callbacks used for flow control.
* In `src/wifi`, a new rate control (MinstrelHT) has been added for 802.11n/ac modes.
* In `src/wifi`, a new helper (WifiMacHelper) is added and is a merged helper from all previously existing MAC helpers (NqosWifiMacHelper, QosWifiMacHelper, HtWifiMacHelper and VhtWifiMacHelper).
* It is now possible to use RIPv2 in IPv4 network simulations.

### Changes to existing API

* TCP-related changes:
  * Classes TcpRfc793, TcpTahoe, and TcpReno were removed.
  * The `TcpNewReno` log component was effectively replaced by `TcpCongestionOps`
* TCP Hybla and HighSpeed have been added.
* Added the concept of Congestion State Machine inside TcpSocketBase.
* Merged Fast Recovery and Fast Retransmit inside TcpSocketBase.
* Some member variables have been moved from TcpSocketBase inside TcpSocketState. Attributes are not touched.
* Congestion control split from TcpSocketBase as subclass of TcpCongestionOps.
* Added Rx and Tx callbacks on TcpSocketBase.
* Added BytesInFlight trace source on TcpSocketBase. The trace is updated when the implementation requests the value.
* Added attributes about the number of connection and data retransmission attempts.
* ns-3 is now capable of serializing SLL (a.k.a. cooked) headers. This is used in DCE to allow the generation of pcap directly readable by wireshark.
* In the WifiHelper class in the wifi module, Default has been declared deprecated. This is now immediately handled by the constructor of the class.
* The API for configuring 802.11n/ac aggregation has been modified to be more user friendly. As any MAC layer attributes, aggregation parameters can now also be configured through WifiMacHelper::SetType.
* The class Queue and subclasses derived from it have been changed in two ways:
  * Queues no longer enqueue simple Packets but instead enqueue QueueItem objects, which include Packet but possibly other information such as headers.
  * The attributes governing the mode of operation (packets or bytes) and the maximum size have been moved to base class Queue.
* Users of advanced queues (RED, CoDel) who have been using them directly in the NetDevice will need to adjust to the following changes:
  * RED and CoDel are no longer specializations of the Queue class, but are now specializations of the new QueueDisc class. This means that RED and CoDel can now be installed in the context of the new Traffic Control layer instead of as queues in (some) NetDevices. The reason for such a change is to make the ns-3 stack much more similar to that of real operating systems (Linux has been taken as a reference). Queuing disciplines such as RED and CoDel can now be tested with all the NetDevices, including WifiNetDevices.
  * NetDevices still use queues to buffer packets. The only subclass of Queue currently available for this purpose is DropTailQueue. If one wants to approximate the old behavior, one needs to set the DropTailQueue MaxPackets attribute to very low values, e.g., 1.
  * The Traffic Control layer features a mechanism by which packets dropped by the NetDevice are requeued in the queue disc (more precisely: if NetDevice::Send returns false, the packet is requeued), so that they are retransmitted later. This means that the MAC drop traces may include packets that have not been actually lost, because they have been dropped by the device, requeued by the traffic control layer and successfully retransmitted. To get the correct number of packets that have been actually lost, one has to subtract the number of packets requeued from the number of packets dropped as reported by the MAC drop trace.

### Changes to build system

* Waf was upgraded to 1.8.19
* A new waf build option, --check-profile, was added to allow users to check the currently active build profile. It is discussed in bug 2202 in the tracker.

### Changed behavior

This section is for behavioral changes to the models that were not due to a bug fix.

* TCP behavioral changes:
  * TCP closes connection after a number of failed segment retries, rather than trying indefinitely. The maximum number of retries, for both SYN attempts and data attempts, is controlled by attributes.
  * Congestion algorithms not compliant with Fast Retransmit and Fast Recovery (TCP 793, Reno, Tahoe) have been removed.
* 802.11n/ac MPDU aggregation is now enabled by default for both `AC_BE` and `AC_VI`.
* The introduction of the traffic control layer leads to some additional buffering by default in the stack; when a device queue fills up, additional packets become enqueued at the traffic control layer.

## Changes from ns-3.23 to ns-3.24

### New API

* In `src/wifi`, several changes were made to enable partial 802.11ac support:
* A new helper (VhtWifiMacHelper) was added to set up a Very high throughput (VHT) MAC entity.
* A new standard value has been added that enables the new 11ac data rates.
* A new 11ac preamble has been added.
* A new information element has been added: VhtCapabilities. This information element is added to the MAC frame header if the node is a VHT node. This VhtCapabilities information element is used to advertise the VHT capabilities of the node to other nodes in the network.
* The ArpCache API was extended to allow the manual removal of ArpCache entries and the addition of permanent (static) entries for IPv4.
* The SimpleChannel in the `network` module now allows per-NetDevice blacklists, in order to do hidden terminal testcases.

### Changes to existing API

* The signatures on several TcpHeader methods were changed to take const arguments.
* class TcpL4Protocol replaces Send() methods with SendPacket(), and adds new methods to AddSocket() and RemoveSocket() from a node. Also, a new PacketReceived() method was introduced to get the TCP header of an incoming packet and check its checksum.
* The CongestionWindow and SlowStartThreshold trace sources have been moved from the TCP subclasses such as NewReno, Reno, Tahoe, and Westwood to the TcpSocketBase class.
* The WifiMode object has been refactored:
  * 11n data rates are now renamed according to their MCS value. E.g. OfdmRate65MbpsBW20MHz has been renamed into HtMcs7. 11ac data rates have been defined according to this new renaming.
  * HtWifiMacHelper and VhtWifiMacHelper provide a helper to convert a MCS value into a data rate value.
  * The channel width is no longer tied to the wifimode. It is now included in the TXVECTOR.
  * The physical bitrate is no longer tied to the wifimode. It is computed based on the selected wifimode and on the TXVECTOR parameters (channel width, guard interval and number of spatial streams).

### Changes to build system

* Waf was upgraded to 1.8.12
* Waf scripts and test.py test runner program were made compatible with Python 3

### Changed behavior

This section is for behavioral changes to the models that were not due to a bug fix.

## Changes from ns-3.22 to ns-3.23

### New API

* The mobility module includes a GeographicPositions class used to convert geographic to cartesian coordinates, and to generate randomly distributed geographic coordinates.
* The spectrum module includes new TvSpectrumTransmitter classes and helpers to create television transmitter(s) that transmit PSD spectrums customized by attributes such as modulation type, power, antenna type, channel frequency, etc.

### Changes to existing API

* In LteSpectrumPhy, LtePhyTxEndCallback and the corresponding methods have been removed, since they were unused.
* In the DataRate class in the network module, CalculateTxTime has been declared deprecated. CalculateBytesTxTime and CalculateBitsTxTime are to be used instead. The return value is a Time, instead of a double.
* In the Wi-Fi InterferenceHelper, the interference event now takes the WifiTxVector as an input parameter, instead of the WifiMode. A similar change was made to the WifiPhy::RxOkCallback signature.

### Changes to build system

* None

### Changed behavior

This section is for behavioral changes to the models that were not due to a bug fix.

* In Wi-Fi, HT stations (802.11n) now support two-level aggregation. The InterferenceHelper now distinguishes between the PLCP and regular payload reception, for higher fidelity modeling. ACKs are now sent using legacy rates and preambles. Access points now establish BSSBasicRateSet for control frame transmissions. PLCP header and PLCP payload reception have been decoupled to improve PHY layer modeling accuracy. RTS/CTS with A-MPDU is now fully supported.
* The mesh module was made more compliant to the IEEE 802.11s-2012 standard and packet traces are now parseable by Wireshark.

## Changes from ns-3.21 to ns-3.22

### New API

* New classes were added for the PARF and APARF WiFi power and rate control mechanisms.
* Support for WiFi 802.11n MPDU aggregation has been added.
* Additional support for modeling of vehicular WiFi networks has been added, including the channel-access coordination feature of IEEE 1609.4. In addition, a Basic Safety Message (BSM) packet generator and related statistics-gathering classes have been added to the wave module.
* A complete LTE release bearer procedure is now implemented which can be invoked by calling the new helper method LteHelper::DeActivateDedicatedEpsBearer ().
* It is now possible to print the Neighbor Cache (ARP and NDISC) by using the RoutingProtocolHelper
* A TimeProbe class has been added to the data collection framework in the stats module, enabling TracedValues emitting values of type ns3::Time to be handled by the framework.
* A new attribute `ClockGranularity` was added to the TcpSocketBase class, to control modeling of RTO calculation.

### Changes to existing API

* Several deprecated classes and class methods were removed, including `EmuNetDevice`, `RandomVariable` and derived classes, `Packet::PeekData()`, `Ipv6AddressHelper::NewNetwork(Ipv6Address, Ipv6Prefix)`, `Ipv6InterfaceContainer::SetRouter()`, `Ipv4Route::GetOutputTtl()`, `TestCase::AddTestCase(TestCase*)`, and `TestCase::GetErrorStatus()`.
* Print methods involving routing tables and neighbor caches, in classes `Ipv4RoutingHelper` and `Ipv6RoutingHelper`, were converted to static methods.
* `PointerValue` attribute types in class `UanChannel (NoiseModel)`, `UanPhyGen (PerModel and SinrModel)`, `UanPhyDual (PerModelPhy1, PerModelPhy2, SinrModelPhy1, and SinrModelPhy2)`, and `SimpleNetDevice (TxQueue)`, were changed from `PointerValue` type to `StringValue` type, making them configurable via the `Config` subsystem.
* `WifiPhy::CalculateTxDuration()` and `WifiPhy::GetPayloadDurationMicroSeconds ()` now take an additional frequency parameter.
* The attribute `Recievers` in class `YansWifiPhy` was misspelled, so this has been corrected to `Receivers`.
* We have now documented the callback function signatures for all `TracedSources`, using an extra (fourth) argument to `TypeId::AddTraceSource` to pass the fully-qualified name of the signature typedef. To ensure that future TraceSources are similarly documented, the three argument version of AddTraceSource has been deprecated.
* The `MinRTO` attribute of the RttEstimator class was moved to the TcpSocketBase class. The `Gain` attribute of the RttMeanDeviation class was replaced by new `Alpha` and `Beta` attributes.
* Attributes of the TcpTxBuffer and TcpRxBuffer class are now accessible through the TcpSocketBase class.
* The LrWpanHelper class has a new constructor allowing users to configure a MultiModelSpectrumChannel as an option, and also provides Set/Get API to allow users to access the underlying channel object.

### Changes to build system

* waf was upgraded to version 1.7.16

### Changed behavior

This section is for behavioral changes to the models that were not due to a bug fix.

* The default value of the `Speed` attribute of `ConstantSpeedPropagationDelayModel` was changed from `300,000,000 m/s` to `299,792,458 m/s` (speed of light in a vacuum), causing propagation delays using this model to vary slightly.
* The `LrWpanHelper` object was previously instantiating only a `LogDistancePropagationLossModel` on a `SingleModelSpectrumChannel`, but no `PropagationDelayModel`. The constructor now adds by default a `ConstantSpeedPropagationDelayModel`.
* The Nix-vector routing implementation now uses a lazy flush mechanism, which dramatically speeds up the creation of large topologies.

## Changes from ns-3.20 to ns-3.21

### New API

* New `const double& SpectrumValue::operator[] (size_t index) const`.
* A new TraceSource has been added to TCP sockets: SlowStartThreshold.
* New method CommandLine::AddValue (name, attributePath) to provide a shorthand argument `name` for the Attribute `path`. This also has the effect of including the help string for the Attribute in the Usage message.
* The GSoC 2014 project in the LTE module has brought some additional APIs:
  * a new abstract class LteFfrAlgorithm, which every future implementation of frequency reuse algorithm should inherit from
  * a new SAPs: one between MAC Scheduler and FrAlgorithm, one between RRC and FrAlgorithm
  * new attribute to enable Uplink Power Control in LteUePhy
  * new LteUePowerControl class, an implementation of Uplink Power Control, which is configurable by attributes. ReferenceSignalPower is sent by eNB in SIB2. Uplink Power Control in Closed Loop Accumulative Mode is enabled by default
  * seven different Frequency Reuse Algorithms (each has its own attributes):
    * LteFrNoOpAlgorithm
    * LteFrHardAlgorithm
    * LteFrStrictAlgorithm
    * LteFrSoftAlgorithm
    * LteFfrSoftAlgorithm
    * LteFfrEnhancedAlgorithm
    * LteFfrDistributedAlgorithm
  * attribute in LteFfrAlgorithm to set FrCellTypeId which is used in automatic Frequency Reuse algorithm configuration
  * LteHelper has been updated with new methods related to frequency reuse algorithm: SetFfrAlgorithmType and SetFfrAlgorithmAttribute
* A new SimpleNetDeviceHelper can now be used to install SimpleNetDevices.
* New PacketSocketServer and PacketSocketClient apps, meant to be used in tests.
* Tcp Timestamps and Window Scale options have been added and are enabled by default (controllable by attribute).
* A new CoDel queue model has been added to the `internet` module.
* New test macros `NS_TEST_ASSERT_MSG_GT_OR_EQ()` and `NS_TEST_EXPECT_MSG_GT_OR_EQ()` have been added.

### Changes to existing API

* `Icmpv6L4Protocol::ForgeEchoRequest` is now returning a packet with the proper IPv6 header.
* The TCP socket Attribute `SlowStartThreshold` has been renamed `InitialSlowStartThreshold` to clarify that the effect is only on the initial value.
* all schedulers were updated to interact with FR entity via FFR-SAP. Only PF, PSS, CQA, FD-TBFQ, TD-TBFQ schedulers supports Frequency Reuse functionality. In the beginning of scheduling process, schedulers ask FR entity for available RBGs and then ask if UE can be scheduled on RB
* eNB RRC interacts with FFR entity via RRC-FFR SAP
* new DL-CQI generation approach was implemented. Now DL-CQI is computed from control channel as signal and data channel (if received) as interference. New attribute in LteHelper was added to specify DL-CQI generation approach. New approach is default one in LteHelper
* RadioEnvironmentMap can be generated for Data or Control channel and for specified RbId; Data or Control channel and RbId can be configured by new attributes in RadioEnvironmentMapHelper
* lte-sinr-chunk-processor refactored to lte-chunk-processor. Removed all lte-xxx-chunk-processor implementations
* BindToNetDevice affects also sockets using IPv6.
* BindToNetDevice now calls implicitly Bind (). To bind a socket to a NetDevice and to a specific address, the correct sequence is Bind (address) - BindToNetDevice (device). The opposite will raise an error.

### Changes to build system

* None for this release.

### Changed behavior

* Behavior will be changed due to the list of bugs fixed (listed in [RELEASE_NOTES.md](RELEASE_NOTES.md)); users are requested to review that list as well.

## Changes from ns-3.19 to ns-3.20

### New API

* Models have been added for low-rate, wireless personal area networks (LR-WPAN) as specified by IEEE standard 802.15.4 (2006). The current emphasis is on the unslotted mode of 802.15.4 operation for use in Zigbee, and the scope is limited to enabling a single mode (CSMA/CA) with basic data transfer capabilities. Association with PAN coordinators is not yet supported, nor the use of extended addressing. Interference is modeled as AWGN but this is currently not thoroughly tested. The NetDevice Tx queue is not limited, i.e., packets are never dropped due to queue becoming full. They may be dropped due to excessive transmission retries or channel access failure.
* A new IPv6 routing protocol has been added: RIPng. This protocol is an Interior Gateway Protocol and it is available in the Internet module.
* A new LTE MAC downlink scheduling algorithm named Channel and QoS Aware (CQA) Scheduler is provided by the new `ns3::CqaFfMacScheduler` object.
* Units may be attached to Time objects, to facilitate specific output formats (see Time::As())
* FlowMonitor `SerializeToXml` functions are now directly available from the helper.
* Access to OLSR's HNA table has been enabled

### Changes to existing API

* The SixLowPan model can now use uncompressed IPv6 headers. An option to define the minimum compressed packet size has been added.
* MinDistance wsa replaced by MinLoss in FriisPropagationLossModel, to better handle conditions outside of the assumed far field region.
* In the DSR model, the attribute `DsrOptionRerrHeader::ErrorType` has been removed.

### Changes to build system

* Python 3.3 is now supported for Python bindings for ns-3. Python 3.3 support for API scanning is not supported. Python 3.2 is not supported.
* Enable selection of high precision `int64x64_t` implementation at configure time, for debugging purposes.
* Optimized builds are now enabling signed overflow optimization (`-fstrict-overflow`) and for gcc 4.8.2 and greater, also warning for cases where an optimizization may occur due to compiler assumption that overflow will not occur.

### Changed behavior

* The Internet FlowMonitor can now track IPv6 packets.
* `Ipv6Extension::m_dropTrace` has been removed. `Ipv6L3Protocol::m_dropTrace` is now fired when appropriate.
* IPv4 identification field value is now dependent on the protocol field.
* Point-to-point trace sources now contain PPP headers

## Changes from ns-3.18.1 to ns-3.19

### New API

* A new wifi extension for vehicular simulation support is available in the src/wave directory. The current code represents an interim capability to realize an IEEE 802.11p-compliant device, but without the WAVE extensions (which are planned for a later patch). The WaveNetDevice modelled herein enforces that a WAVE-compliant physical layer (at 5.9 GHz) is selected, and does not require any association between devices (similar to an adhoc WiFi MAC), but is otherwise similar (at this time) to a WifiNetDevice. WAVE capabililties of switching between control and service channels, or using multiple radios, are not yet modelled.
* New SixLowPanNetDevice class providing a shim between IPv6 and real NetDevices. The new module implements 6LoWPAN: "Transmission of IPv6 Packets over IEEE 802.15.4 Networks" (see [RFC 4944](http://www.ietf.org/rfc/rfc4944.txt) and [RFC 6262](http://www.ietf.org/rfc/rfc6262.txt)), resulting in a heavy header compression for IPv6 packets. The module is intended to be used on 802.15.4 NetDevices, but it can be used over other NetDevices. See the manual for further discussion.
* LteHelper has been updated with some new APIs:
  * new overloaded Attach methods to enable UE to automatically determine the eNodeB to attach to (using initial cell selection);
  * new methods related to handover algorithm: SetHandoverAlgorithmType and SetHandoverAlgorithmAttribute;
  * a new attribute AnrEnabled to activate/deactivate Automatic Neighbour Relation (ANR) function; and
  * a new method SetUeDeviceAttribute for configuring LteUeNetDevice.
* The GSoC 2013 project in the LTE module has brought some additional APIs:
  * a new abstract class LteHandoverAlgorithm, which every future implementation of automatic handover trigger should inherit from;
  * new classes LteHandoverAlgorithm and LteAnr as sub-modules of LteEnbNetDevice class; both interfacing with the LteEnbRrc sub-module through Handover Management SAP and ANR SAP;
  * new attributes in LteEnbNetDevice and LteUeNetDevice classes related to Closed Subscriber Group (CSG) functionality in initial cell selection;
  * new attributes in LteEnbRrc for configuring UE measurements' filtering coefficient (i.e., quantity configuration);
  * a new public method AddUeMeasReportConfig in LteEnbRrc for setting up custom UE measurements' reporting configuration; measurement reports can then be captured from the RecvMeasurementReport trace source; and
  * new trace sources in LteUeRrc to capture more events, such as System Information messages (MIB, SIB1, SIB2), initial cell selection, random access, and handover.
* A new parallel scheduling algorithm based on null messages, a common parallel DES scheduling algorithm, has been added. The null message scheduler has better scaling properties when running on some scenarios with large numbers of nodes since it does not require a global communication.

### Changes to existing API

* It is now possible to use `Ipv6PacketInfoTag` from UDP applications in the same way as with Ipv4PacketInfoTag. See Doxygen for current limitations in using `Ipv[4,6]PacketInfoTag` to set IP properties.
* A change is introduced for the usage of the `EpcHelper` class. Previously, the `EpcHelper` class included both the API definition and its (only) implementation; as such, users would instantiate and use the `EpcHelper` class directly in their simulation programs. From now on, `EpcHelper` is just the base class defining the API, and the implementation has been moved to derived classes; as such, users are now expected to use one of the derived classes in their simulation program. The implementation previously provided by the `EpcHelper` class has been moved to the new derived class `PointToPointEpcHelper`.
* The automatic handover trigger and ANR functions in LTE module have been moved from `LteEnbRrc` class to separate classes. As a result, the related attributes, e.g., `ServingCellHandoverThreshold`, `NeighbourCellHandoverOffset`, `EventA2Threshold`, and `EventA4Threshold` have been removed from `LteEnbRrc` class. The equivalent attributes are now in `A2A4RsrqHandoverAlgorithm` and `LteAnr` classes.
* Master Information Block (MIB) and System Information Block Type 1 (SIB1) are now transmitted as LTE control messages, so they are no longer part of RRC protocol.
* UE RRC state model in LTE module has been considerably modified and is not backward compatible with the previous state model.
* Additional time units (Year, Day, Hour, Minute) were added to the time value class that represents simulation time; the largest unit prior to this addition was Second.
* SimpleNetDevice and SimpleChannel are not so simple anymore. SimpleNetDevice can be now a Broadcast or PointToPoint NetDevice, it can have a limited bandwidth and it uses an output queue.

### Changes to build system

### Changed behavior

* For the TapBridge device, in UseLocal mode there is a MAC learning function. TapBridge has been waiting for the first packet received from tap interface to set the address of the bridged device to the source address of the first packet. This has caused problems with WiFi. The new behavior is that after connection to the tap interface, ns-3 learns the MAC address of that interface with a system call and immediately sets the address of the bridged device to the learned one. See [bug 1777](https://www.nsnam.org/bugzilla/show_bug.cgi?id=1777) for more details.
* TapBridge device now correctly implements IsLinkUp() method.
* IPv6 addresses and routing tables are printed like in Linux `route -A inet6` command.
* A change in `Ipv[4,6]Interface` enforces the correct behaviour of IP when a device do not support the minimum MTU requirements. This is set to 68 and 1280 octets respectively. IP simulations that may have run over devices with smaller MTUs than 68 or 1280, respectively, will no longer be able to use such devices.

## Changes from ns-3.18 to ns-3.18.1

### New API

* It is now possible to randomize the time of the first beacon from an access point. Use an attribute `EnableBeaconJitter` to enable/disable this feature.
* A new FixedRoomPositionAllocator helper class is available; it allows one to generate a random position uniformly distributed in the volume of a chosen room inside a chosen building.

### Changes to existing API

* Logging wildcards: allow `***` as synonym for `*=**` to turn on all logging.
* The log component list (`NS_LOG=print-list`) is now printed alphabetically.
* Some deprecated IEEE 802.11p code has been removed from the wifi module

### Changes to build system

* The Python API scanning system (`./waf --apiscan`) has been fixed (bug 1622)
* Waf has been upgraded from 1.7.11 to 1.7.13

### Changed behavior

* Wifi simulations have additional jitter on AP beaconing (see above) and some bug fixes have been applied to wifi module (see [RELEASE_NOTES.md](RELEASE_NOTES.md))

## Changes from ns-3.17 to ns-3.18

### New API

* New features have been added to the LTE module:
  * PHY support for UE measurements (RSRP and RSRQ)
  * RRC support for UE measurements (configuration, execution, reporting)
  * Automatic Handover trigger based on RRC UE measurement reports
* Data collection components have been added in the `src/stats` module. Data collection includes a Probe class that attaches to ns-3 trace sources to filter their output, and two Aggregator classes for marshaling probed data into text files or gnuplot plots. The ns-3 tutorial has been extended to illustrate basic functionality.
* In `src/wifi`, several changes were made to enable partial 802.11n support:
  * A new helper (HtWifiMacHelper) was added to set up a High Throughput (HT) MAC entity
  * New attributes were added to help the user setup a High Throughput (HT) PHY entity. These attributes can be set using the YansWifiPhyHelper
  * A new standard value has been added that enables the new 11n data rates.
  * New 11n preambles has been added (Mixed format and greenfield). To be able to change Tx duration according to the preamble used, a new class TxVector has been added to carry the transmission parameters (mode, preamble, stbc,..). Several functions have been updated to allow the passage of TxVector instead of WifiMode in MacLow, WifiRemoteStationManager, WifiPhy, YansWifiPhy,..
  * A new information element has been added: HTCapabilities. This information element is added to the MAC frame header if the node is an HT node. This HTCapabilities information element is used to advertise the HT capabilities of the node to other nodes in the network
* InternetStackHelper has two new functions:SetIpv4ArpJitter (bool enable) and SetIpv6NsRsJitter (bool enable) to enable/disable the random jitter on the transmission of IPv4 ARP Request and IPv6 NS/RS.
* Bounds on valid time inputs for time attributes can now be enabled. See attribute-test-suite.cc for an example.
* New generic hash function interface provided in the simulation core. Two hash functions are provided: murmur3 (default), and the venerable FNV1a. See the Hash Functions section in the ns-3 manual.
* New Mac16Address has been added. It can be used with IPv6 to make an Autoconfigured address.
* Mac64Address support has been extended. It can now be used with IPv6 to make an Autoconfigured address.
* IPv6 can now detect and use Path-MTU. See examples/ipv6/fragmentation-ipv6-two-MTU.cc for an example.
* Radvd application has a new Helper. See the updated examples/ipv6/radvd.cc for an example.

### Changes to existing API

* The Ipv6InterfaceContainer functions to set a node in forwarding state (i.e., a router) and to install a default router in a group of nodes have been extensively changed. The old function `void Ipv6InterfaceContainer::SetRouter (uint32_t i, bool router)` is now DEPRECATED.
* The documentation's IPv6 addresses (2001:db8::/32, RFC 3849) are now dropped by routers.
* The `src/tools` module has been removed, and most files migrated to `src/stats`. For users of these programs (the statistics-processing in average.h, or the gnuplot support), the main change is likely to be replacing the inclusion of `tools-module.h` with `stats-module.h`. Users of the event garbage collector, previously in tools, will now include it from the core module.
* The Ipv6 UnicastForwardCallback and MulticastForwardCallback have a new parameter, the NetDevice the packet has been received from. Existing Ipv6RoutingProtocols should update their RouteInput function accordingly, e.g., from ucb (rtentry, p, header); to ucb (idev, rtentry, p, header);
* The previous buildings module relied on a specific MobilityModel called BuildingsMobilityModel, which supported buildings but only allowed static positions. This mobility model has been removed. Now, the Buildings module instead relies on a new class called MobilityBuildingInfo which can be aggregated to any MobilityModel. This allows having moving nodes in presence of buildings with any of the existing MobilityModels.
* All functions in WifiRemoteStationManager named GetXxxMode have been changed to GetXxxTxVector

### Changes to build system

* Make references to bug id's in doxygen comments with `\bugid{num}`, where num is the bug id number. This form will generate a link to the bug in the bug database.

### Changed behavior

* Now it is possible to request printing command line arguments to the desired output stream using `PrintHelp` or `operator <<`

  ```cpp
  CommandLine cmd;
  cmd.Parse (argc, argv);
  ...

  std::cerr << cmd;
  ```

  or

  ```cpp
  cmd.PrintHelp (std::cerr);
  ```

* Command line boolean arguments specified with no integer value (e.g. `--boolArg`) will toggle the value from the default, instead of always setting the value to true.
* IPv4's ARP Request and IPv6's NS/RS are now transmitted with a random delay. The delay is, by default, a uniform random variable in time between 0 and 10ms. This is aimed at preventing reception errors due to collisions during wifi broadcasts when the sending behavior is synchronized (e.g. due to applications starting at the same time on several different nodes). This behaviour can be modified by using ArpL3Protocol's `RequestJitter` and Icmpv6L4Protocol's `SolicitationJitter` attributes or by using the new `InternetStackHelper` functions.
* AODV Hellos are disabled by default. The performance with Hellos enabled and disabled are almost identical. With Hellos enabled, AODV will suppress hellos from transmission, if any recent broadcast such as RREQ was transmitted. The attribute n`s3::aodv::RoutingProtocol::EnableHello` can be used to enable/disable Hellos.

## Changes from ns-3.16 to ns-3.17

### New API

* New TCP Westwood and Westwood+ models
* New FdNetDevice class providing a special NetDevice that is able to read and write traffic from a file descriptor. Three helpers are provided to associate the file descriptor with different underlying devices:
  * `EmuFdNetDeviceHelper` (to associate the ns/3 device with a physical device in the host machine). This helper is intended to eventually replace the EmuNetDevice in src/emu.
  * `TapFdNetDeviceHelper` (to associate the ns-3 device with the file descriptor from a tap device in the host machine)
  * `PlanteLabFdNetDeviceHelper` (to automate the creation of tap devices in PlanetLab nodes, enabling ns/3 simulations that can send and receive traffic though the Internet using PlanetLab resource.
* In `Ipv4ClickRouting`, the following APIs were added:
  * `Ipv4ClickRouting::SetDefines()`, accessible through `ClickInternetStackHelper::SetDefines()`, for the user to set Click defines from the ns-3 simulation file.
  * `SIMCLICK_GET_RANDOM_INT` click-to-simulator command for ns-3 to drive Click's random number generation.
* LTE module
  * New user-visible LTE API
    * Two new methods have been added to LteHelper to enable the X2-based handover functionality: AddX2Interface, which setups the X2 interface between two eNBs, and HandoverRequest, which is a convenience method that schedules an explicit handover event to be executed at a given point in the simulation.
    * the new LteHelper method EnablePhyTraces can now be used to enable the new PHY traces
  * New internal LTE API
    * New LTE control message classes DlHarqFeedbackLteControlMessage, RachPreambleLteControlMessage, RarLteControlMessage, MibLteControlMessage
    * New class UeManager
    * New LteRadioBearerInfo subclasses LteSignalingRadioBearerInfo, LteDataRadioBearerInfo
    * New LteSinrChunkProcessor subclasses LteRsReceivedPowerChunkProcessor, LteInterferencePowerChunkProcessor
* New DSR API
  * Added PassiveBuffer class to save maintenance packet entry for passive acknowledgment option
  * Added FindSourceEntry function in RreqTable class to keep track of route request entry received from same source node
  * Added NotifyDataReceipt function in DsrRouting class to notify the data receipt of the next hop from link layer. This is used for the link layer acknowledgment.
* New Tag, PacketSocketTag, to carry the destination address of a packet and the packet type
* New Tag, DeviceNameTag, to carry the ns-3 device name from where a packet is coming
* New Error Model, BurstError model, to determine which bursts of packets are errored corresponding to an underlying distribution, burst rate, and burst size

### Changes to existing API

* ns3::Object and subclasses DoStart has been renamed to DoInitialize
* ns3::Object and subclasses Start has been renamed to Initialize
* EnergySource StartDeviceModels renamed to InitializeDeviceModels
* A typo was fixed in an LTE variable name. The variable ns3::AllocationRetentionPriority::preemprionVulnerability was changed to preemptionVulnerability.
* Changes in TestCase API
  * TestCase has new enumeration TestDuration containing `QUICK`, `EXTENSIVE`, `TAKES_FOREVER`
* TestCase constructor now requires TestDuration, old constructor marked deprecated
* Changes in LTE API
  * User-visible LTE API
    * The previous LteHelper method ActivateEpsBearer has been now replaced by two alternative methods: ActivateDataRadioBearer (to be used when the EPC model is not used) and ActivateDedicatedEpsBearer (to be used when the EPC model is used). In the case where the EPC model is used, the default EPS bearer is not automatically activated without the need for a specific method to be called.
  * Internal LTE API
    * EpcHelper added methods AddUe, AddX2Interface. Method AddEnb now requires a cellId. Signature of ActivateEpsBearer changed to `void ActivateEpsBearer (Ptr ueLteDevice, uint64_t imsi, Ptr tft, EpsBearer bearer)`
    * LteHelper added methods EnableDlPhyTraces, EnableUlPhyTraces, EnableDlTxPhyTraces, EnableUlTxPhyTraces, EnableDlRxPhyTraces, EnableUlRxPhyTraces
    * LteHelper removed methods EnableDlRlcTraces, EnableUlRlcTraces, EnableDlPdcpTraces, EnableUlPdcpTraces
    * RadioBearerStatsCalculator added methods (Set/Get)StartTime, (Set/Get)Epoch, RescheduleEndEpoch, EndEpoch
    * RadioBearerStatsCalculator removed methods StartEpoch, CheckEpoch
    * RadioBearerStatsCalculator methods UlTxPdu, DlRxPdu now require a cellId
    * EpcEnbApplication constructor now requires Ipv4Addresses enbS1uAddress and sgwS1uAddress as well as cellId
    * EpcEnbApplication added methods SetS1SapUser, GetS1SapProvider, SetS1apSapMme and GetS1apSapEnb
    * EpcEnbApplication removed method ErabSetupRequest
    * EpcSgwPgwApplication added methods SetS11SapMme, GetS11SapSgw, AddEnb, AddUe, SetUeAddress
    * lte-common.h new structs PhyTransmissionStatParameters and PhyReceptionStatParameters used in TracedCallbacks
    * LteControlMessage new message types `DL_HARQ`, `RACH_PREAMBLE`, `RAR`, `MIB`
    * LteEnbCmacSapProvider new methods RemoveUe, GetRachConfig, AllocateNcRaPreamble, AllocateTemporaryCellRnti
    * LteEnbPhy new methods GetLteEnbCphySapProvider, SetLteEnbCphySapUser, GetDlSpectrumPhy, GetUlSpectrumPhy, CreateSrsReport
    * LteEnbPhy methods DoSendMacPdu, DoSetTransmissionMode, DoSetSrsConfigurationIndex, DoGetMacChTtiDelay, DoSendLteControlMessage, AddUePhy, DeleteUePhy made private
    * LteEnbPhySapProvider removed methods SetBandwidth, SetTransmissionMode, SetSrsConfigurationIndex, SetCellId
    * LteEnbPhySapUser added methods ReceiveRachPreamble, UlInfoListElementHarqFeedback, DlInfoListElementHarqFeedback
    * LtePdcp added methods (Set/Get)Status
    * LtePdcp DoTransmitRrcPdu renamed DoTransmitPdcpSdu
    * LteUeRrc new enum State. New methods SetLteUeCphySapProvider, GetLteUeCphySapUser, SetLteUeRrcSapUser, GetLteUeRrcSapProvider, GetState, GetDlEarfcn, GetDlBandwidth, GetUlBandwidth, GetCellId, SetUseRlcSm . GetRnti made const.
    * LteUeRrc removed methods ReleaseRadioBearer, GetLcIdVector, SetForwardUpCallback, DoRrcConfigurationUpdateInd
    * LtePdcpSapProvider struct TransmitRrcPduParameters renamed TransmitPdcpSduParameters. Method TransmitRrcPdu renamed TransmitPdcpSdu
    * LtePdcpSapUser struct ReceiveRrcPduParameters renamed ReceivePdcpSduParameters. Method ReceiveRrcPdu renamed TransmitPdcpSdu
    * LtePdcpSpecificLtePdcpSapProvider method TransmitRrcPdu renamed TransmitPdcpSdu
    * LtePdcpSpecificLtePdcpSapUser method ReceiveRrcPdu renamed ReceivePdcpSdu. Method ReceiveRrcPdu renamed ReceivePdcpSdu
    * LtePhy removed methods DoSetBandwidth and DoSetEarfcn
    * LtePhy added methods ReportInterference and ReportRsReceivedPower
    * LteSpectrumPhy added methods SetHarqPhyModule, Reset, SetLtePhyDlHarqFeedbackCallback, SetLtePhyUlHarqFeedbackCallback, AddRsPowerChunkProcessor, AddInterferenceChunkProcessor
    * LteUeCphySapProvider removed methods ConfigureRach, StartContentionBasedRandomAccessProcedure, StartNonContentionBasedRandomAccessProcedure
    * LteUeMac added method AssignStreams
    * LteUeNetDevice methods GetMac, GetRrc, GetImsi made const
    * LteUeNetDevice new method GetNas
    * LteUePhy new methods GetLteUeCphySapProvider, SetLteUeCphySapUser, GetDlSpectrumPhy, GetUlSpectrumPhy, ReportInterference, ReportRsReceivedPower, ReceiveLteDlHarqFeedback
    * LteUePhy DoSendMacPdu, DoSendLteControlMessage, DoSetTransmissionMode, DoSetSrsConfigurationIndex made private
    * LteUePhySapProvider removed methods SetBandwidth, SetTransmissionMode, SetSrsConfigurationIndex
    * LteUePhySapProvider added method SendRachPreamble

* AnimationInterface method EnableIpv4RouteTracking returns reference to calling AnimationInterface object
* To make the API more uniform across the various PropagationLossModel classes, the Set/GetLambda methods of the FriisPropagationLossModel and TwoRayGroundPropagationLossModel classes have been changed to Set/GetFrequency, and now a Frequency attribute is exported which replaces the pre-existing Lambda attribute. Any previous user code setting a value for Lambda should be changed to set instead a value of Frequency = C / Lambda, with C = 299792458.0.

### Changes to build system

* Waf shipped with ns-3 has been upgraded to version 1.7.10 and custom pkg-config generator has been replaced by Waf's builtin tool.

### Changed behavior

* DSR link layer notification has changed. The model originally used `TxErrHeader` in Ptr to indicate the transmission error of a specific packet in link layer; however, it was not working correctly. The model now uses a different path to implement the link layer notification mechanism; specifically, looking into the trace file to find packet receive events. If the model finds one receive event for the data packet, it is used as the indicator for successful data delivery.

## Changes from ns-3.15 to ns-3.16

### New API

* In the Socket class, the following functions were added:
  * (Set/Get)IpTos - sets IP Type of Service field in the IP headers.
  * (Set/Is)IpRecvTos - tells the socket to pass information about IP ToS up the stack (by adding SocketIpTosTag to the packet).
  * (Set/Get)IpTtl - sets IP Time to live field in the IP headers.
  * (Set/Is)RecvIpTtl - tells the socket to pass information about IP TTL up the stack (by adding SocketIpTtlTag to the packet).
  * (Set/Is)Ipv6Tclass - sets Traffic Class field in the IPv6 headers.
  * (Set/Is)Ipv6RecvTclass - tells the socket to pass information about IPv6 TCLASS up the stack (by adding SocketIpv6TclassTag to the packet).
  * (Set/Get)Ipv6HopLimit - sets Hop Limit field in the IPv6 headers.
  * (Set/Is)Ipv6RecvHopLimit - tells the socket to pass information about IPv6 HOPLIMIT up the stack (by adding SocketIpv6HoplimitTag to the packet).A user can call these functions to set/get the corresponding socket option. See examples/socket/socket-options-ipv4.cc and examples/socket/socket-options-ipv6.cc for examples.

### Changes to existing API

* In the MobilityHelper class, the functions EnableAscii () and EnableAsciiAll () were changed to use output stream wrappers rather than standard C++ ostreams. The purpose of this change was to make them behave analogously to other helpers in ns-3 that generate ascii traces. Now, the file stream that is open in MobilityHelper is closed nicely upon asserts and program exits.

### Changes to build system

* It's now possible to use distcc when building ns-3. See tutorial for details.

### Changed behavior

* Sending a packet through Ipv4RawSocket now supports checksum in the Ipv4Header. It is still not possible to manually put in arbitrary checksum as the checksum is automatically calculated at Ipv4L3Protocol. The user has to enable checksum globally for this to work. Simply calling Ipv4Header::EnableChecksum() for a single Ipv4Header will not work.
* Now MultiModelSpectrumChannel allows a SpectrumPhy instance to change SpectrumModel at runtime by issuing a call to MultiModelSpectrumChannel::AddRx (). Previously, MultiModelSpectrumChannel required each SpectrumPhy instance to stick with the same SpectrumModel for the whole simulation.

## Changes from ns-3.14 to ns-3.15

### New API

* A RandomVariableStreamHelper has been introduced to assist with using the Config subsystem path names to assign fixed stream numbers to RandomVariableStream objects.

### Changes to existing API

* Derived classes of RandomVariable (i.e. the random variable implementations) have been ported to a new RandomVariableStream base class.
* For a given distribution DistributionVariable (such as UniformVariable), the new class name is DistributionRandomVariable (such as UniformRandomVariable).
* The new implementations are also derived from class ns3::Object and are handled using the ns-3 smart pointer (`Ptr`) class.
* The new variable classes also have a new attributed called `Stream` which allows them to be assigned to a fix stream index when assigned to the underlying pseudo-random stream of numbers.

### Changes to build system

### Changed behavior

* Programs using random variables or models that include random variables may exhibit changed output for a given run number or seed, due to a possible change in the order in which random variables are assigned to underlying pseudo-random sequences. Consult the manual for more information regarding this.

## Changes from ns-3.13 to ns-3.14

### New API

* The new class AntennaModel provides an API for modeling the radiation pattern of antennas.
* The new buildings module introduces an API (classes, helpers, etc) to model the presence of buildings in a wireless network topology.
* The LENA project's implementation of the LTE Mac Scheduler Interface Specification standardized by the Small Cell Forum (formerly Femto Forum) is now available for use with the LTE module.

### Changes to existing API

* The Ipv6RawSocketImpl `IcmpFilter` attribute has been removed. Six new member functions have been added to enable the same functionality.
* IPv6 support for TCP and UDP has been implemented. Socket functions that take an address (e.g. `Send ()`, `Connect ()`, `Bind ()`() can accept an `ns3::Ipv6Address` or a `ns3::Address` in addition to taking an `ns3::Ipv4Address`. (Note that the `ns3::Address` must contain a `ns3::Ipv6Address` or a `ns3::Ipv4Address`, otherwise these functions will return an error). Internally, the socket now stores the remote address as a type `ns3::Address` instead of a type `ns3::Ipv4Address`. The IPv6 Routing Header extension is not currently supported in ns-3 and will not be reflected in the TCP and UDP checksum calculations per RFC 2460. Also note that UDP checksums for IPv6 packets are required per RFC, but remain optional and disabled by default in ns-3 (in the interest of performance).
* When calling `Bind ()` on a socket without an address, the behavior remains the same: it will bind to the IPv4 "any" address (0.0.0.0). In order to `Bind ()` to the IPv6 "any" address in a similar fashion, use `Bind6 ()`.
* The prototype for the `RxCallback` function in the `Ipv6EndPoint` was changed. It now includes the destination IPv6 address of the end point which was needed for TCP. This lead to a small change in the UDP and ICMPv6 L4 protocols as well.
* `Ipv6RoutingHelper` can now print the IPv6 Routing Tables at specific intervals or time. Exactly like `Ipv4RoutingHelper` do.
* New `SendIcmpv6Redirect` attribute (and getter/setter functions) to `Ipv6L3Protocol`. The behavior is similar to Linux's conf `send_redirects`, i.e., enable/disable the ICMPv6 Redirect sending.
* The `SpectrumPhy` abstract class now has a new method

  ```cpp
  virtual Ptr<AntennaModel> GetRxAntenna () = 0;
  ```

  that all derived classes need to implement in order to integrate properly with the newly added antenna model. In addition, a new member variable `Ptr<AntennaModel> txAntenna` has been added to SpectrumSignalParameters in order to allow derived SpectrumPhy classes to provide information about the antenna model used for the transmission of a waveform.

* The Ns2CalendarScheduler event scheduler has been removed.
* `ErrorUnit` enum has been moved into `RateErrorModel` class, and symbols `EU_BIT`, `EU_BYTE` and `EU_PKT` have been renamed to `RateErrorModel::ERROR_UNIT_BIT`, `RateErrorModel::ERROR_UNIT_BYTE` and `RateErrorModel::ERROR_UNIT_PACKET`. `RateErrorModel` class attribute `ErrorUnit` values have also been renamed for consistency, and are now `ERROR_UNIT_BIT`, `ERROR_UNIT_BYTE`, `ERROR_UNIT_PACKET`.
* `QueueMode` enum from `DropTailQueue` and `RedQueue` classes has been unified and moved to `Queue` class. Symbols `DropTailQueue::PACKETS` and `DropTailQueue::BYTES` are now named `Queue::QUEUE_MODE_PACKETS` and `DropTailQueue::QUEUE_MODE_BYTES`. In addition, `DropTailQueue` and `RedQueue` class attributes `Mode` have been renamed for consistency from `Packets` and `Bytes` to `QUEUE_MODE_PACKETS` and `QUEUE_MODE_BYTES`.
* The API of the LTE module has undergone a significant redesign with the merge of the code from the LENA project. The new API is not backwards compatible with the previous version of the LTE module.
* The `Ipv6AddressHelper` API has been aligned with the `Ipv4AddressHelper` API. The helper can be set with a call to `Ipv6AddressHelper::SetBase (Ipv6Address network, Ipv6Prefix prefix)` instead of `NewNetwork (Ipv6Address network, Ipv6Prefix prefix)`. A new `NewAddress (void)` method has been added. Typical usage will involve calls to `SetBase ()`, `NewNetwork ()`, and `NewAddress ()`, as in class `Ipv4AddressHelper`.

### Changes to build system

* The following files are removed:
  * `src/internet/model/ipv4-l4-protocol.cc`
  * `src/internet/model/ipv4-l4-protocol.h`
  * `src/internet/model/ipv6-l4-protocol.cc`
  * `src/internet/model/ipv6-l4-protocol.h`

  and replaced with:

  * `src/internet/model/ip-l4-protocol.cc`
  * `src/internet/model/ip-l4-protocol.h`

### Changed behavior

* Dual-stacked IPv6 sockets are implemented. An IPv6 socket can accept an IPv4 connection, returning the senders address as an IPv4-mapped address (`IPV6_V6ONLY` socket option is not implemented).
* The following `examples/application/helpers` were modified to support IPv6:

  ```text
  csma-layout/examples/csma-star [*]
  netanim/examples/star-animation [*]
  point-to-point-layout/model/point-to-point-star.cc
  point-to-point-layout/model/point-to-point-grid.cc
  point-to-point-layout/model/point-to-point-dumbbell.cc
  examples/udp/udp-echo [*]
  examples/udp-client-server/udp-client-server [*]
  examples/udp-client-server/udp-trace-client-server [*]
  applications/helper/udp-echo-helper
  applications/model/udp-client
  applications/model/udp-echo-client
  applications/model/udp-echo-server
  applications/model/udp-server
  applications/model/udp-trace-client

  [*] Added --useIpv6 flag to switch between IPv4 and IPv6
  ```

## Changes from ns-3.12 to ns-3.13

### Changes to build system

* The underlying version of waf used by ns-3 was upgraded to 1.6.7. This has a few changes for users and developers:
  * by default, `build` no longer has a subdirectory debug or optimized. To get different build directories for different build types, you can use the waf configure `-o` option, e.g.:

  ```shell
  ./waf configure -o shared
  ./waf configure --enable-static -o static
  ```

  * (for developers) the `ns3headers` taskgen needs to be created with a features parameter name:

  ```python
  - headers = bld.new_task_gen('ns3header')
  + headers = bld.new_task_gen(features=['ns3header'])
  ```

  * no longer need to edit `src/wscript` to add a module, just create your module directory inside src and ns-3 will pick it up
  * In WAF 1.6, adding `-Dxxx` options is done via the DEFINES env. var. instead of CXXDEFINES
  * waf env values are always lists now, e.g. `env['PYTHON']` returns `['/usr/bin/python']`, so you may need to add `[0]` to the value in some places

### New API

* In the mobility module, there is a new `MobilityModel::GetRelativeSpeed()` method returning the relative speed of two objects.
* A new `Ipv6AddressGenerator` class was added to generate sequential addresses from a provided base prefix and interfaceId. It also will detect duplicate address assignments.

### Changes to existing API

* In the spectrum module, the parameters to `SpectrumChannel::StartTx ()` and `SpectrumPhy::StartRx ()` methods are now passed using the new struct `SpectrumSignalParameters`. This new struct supports inheritance, hence it allows technology-specific PHY implementations to provide technology-specific parameters in `SpectrumChannel::StartTx()` and `SpectrumPhy::StartRx()`, while at the same time keeping a set of technology-independent parameters common across all spectrum-enabled PHY implementations (i.e., the duration and the power spectral density which are needed for interference calculation). Additionally, the `SpectrumType` class has been removed, since now the type of a spectrum signal can be inferred by doing a dynamic cast on SpectrumSignalParameters. See the [Spectrum API change discussion on ns-developers](http://mailman.isi.edu/pipermail/ns-developers/2011-October/009495.html) for the motivation behind this API change.
* The `WifiPhyStandard` enumerators for specifying half- and quarter-channel width standards has had a change in capitalization:
  * `WIFI_PHY_STANDARD_80211_10Mhz` was changed to `WIFI_PHY_STANDARD_80211_10MHZ`
  * `WIFI_PHY_STANDARD_80211_5Mhz` was changed to `WIFI_PHY_STANDARD_80211_5MHZ`
* In the SpectrumPhy base class, the methods to get/set the `MobilityModel` and the `NetDevice` were previously working with opaque `Ptr<Object>`. Now all these methods have been changed so that they work with `Ptr<NetDevice>` and `Ptr<MobilityModel>` as appropriate. See [Bug 1271](https://www.nsnam.org/bugzilla/show_bug.cgi?id=1271) on bugzilla for the motivation.

### Changed behavior

* TCP bug fixes
  * Connection retries count is a separate variable with the retries limit, so cloned sockets can reset the count
  * Fix bug on RTO that may halt the data flow
  * Make TCP endpoints always holds the accurate address:port info
  * RST packet is sent on closed sockets
  * Fix congestion window sizing problem upon partial ACK in TcpNewReno
  * Acknowledgement is sent, rather than staying silent, upon arrival of unacceptable packets
  * Advance `TcpSocketBase::m_nextTxSequence` after RTO
* TCP enhancements
  * Latest RTT value now stored in variable `TcpSocketBase::m_lastRtt`
  * The list variable `TcpL4Protocol::m_sockets` now always holds all the created, running `TcpSocketBase` objects
  * Maximum announced window size now an attribute, `ns3::TcpSocketBase::MaxWindowSize`
  * `TcpHeader` now recognizes ECE and CWR flags (c.f. RFC3168)
  * Added TCP option handling call in `TcpSocketBase` for future extension
  * Data out of range (i.e. outsize acceptable range of receive window) now computed on bytes, not packets
  * TCP moves from time-wait state to closed state after twice the time specified by attribute `ns3:TcpSocketBase::MaxSegLifeTime`
  * TcpNewReno supports limited transmit (RFC3042) if asserting boolean attribute `ns3::TcpNewReno::LimitedTransmit`
  * Nagle's algorithm supported. Default off, turn on by calling `TcpSocket::SetTcpNoDelay(true)`

## Changes from ns-3.11 to ns-3.12

### Changes to build system

* None for this release

### New API

* New method, `RegularWifiMac::SetPromisc (void)`, to set the interface to promiscuous mode.

### Changes to existing API

* The spelling of the attribute `IntialCellVoltage` from `LiIonEnergySource` was corrected to `InitialCellVoltage`; this will affect existing users who were using the attribute with the misspelling.
* Two trace sources in class WifiPhy have had their names changed:
  * `PromiscSnifferRx` is now `MonitorSnifferRx`
  * `PromiscSnifferTx` is now `MonitorSnifferTx`

### Changed behavior

* IPv4 fragmentation is now supported.

## Changes from ns-3.10 to ns-3.11

### Changes to build system

* **Examples and tests are no longer built by default in ns-3**

  You can now make examples and tests be built in ns-3 in two ways.

  * Using `build.py` when ns-3 is built for the first time:

    ```shell
    ./build.py --enable-examples --enable-tests
    ```

  * Using `waf` once ns-3 has been built:

    ```shell
    ./waf configure --enable-examples --enable-tests
    ```

* **Subsets of modules can be enabled using the ns-3 configuration file**

  A new configuration file, `.ns3rc`, has been added to ns-3 that specifies the modules that should be enabled during the ns-3 build. See the documentation for details.

### New API

* **`int64x64_t`**

  The `int64x64_t` type implements all the C++ arithmetic operators to behave like one of the C++ native types. It is a 64.64 integer type which means that it is a 128bit integer type with 64 bits of fractional precision. The existing `Time` type is now automatically convertible to `int64x64_t` to allow arbitrarily complex arithmetic operations on the content of `Time` objects. The implementation of `int64x64_t` is based on the previously-existing `HighPrecision` type and supersedes it.

### Changes to existing API

* **Wifi TX duration calculation moved from InterferenceHelper to WifiPhy**

  The following static methods have been moved from the InterferenceHelper class to the WifiPhy class:

  ```cpp
  static Time CalculateTxDuration (uint32_t size, WifiMode payloadMode, enum WifiPreamble preamble);
  static WifiMode GetPlcpHeaderMode (WifiMode payloadMode, WifiPreamble preamble);
  static uint32_t GetPlcpHeaderDurationMicroSeconds (WifiMode payloadMode, WifiPreamble preamble);
  static uint32_t GetPlcpPreambleDurationMicroSeconds (WifiMode payloadMode, WifiPreamble preamble);
  static uint32_t GetPayloadDurationMicroSeconds (uint32_t size, WifiMode payloadMode);
  ```

* **Test cases no longer return a boolean value**

  Unit test case `DoRun()` functions no longer return a bool value. Now, they don't return a value at all. The motivation for this change was to disallow users from merely returning `true` from a test case to force an error to be recorded. Instead, test case macros should be used.

* **PhyMac renamed to GenericPhy**

  The `PhyMac` interface previously defined in phy-mac.h has been renamed to `GenericPhy` interface and moved to a new file `generic-phy.h`. The related variables and methods have been renamed accordingly.

* **Scalar**

  The Scalar type has been removed. Typical code such as:

  ```cpp
  Time tmp = ...;
  Time result = tmp * Scalar (5);
  ```

  Can now be rewritten as:

  ```cpp
  Time tmp = ...;
  Time result = Time (tmp * 5);
  ```

* **Multicast GetOutputTtl() commands**

  As part of bug 1047 rework to enable multicast routes on nodes with more than 16 interfaces, the methods `Ipv4MulticastRoute::GetOutputTtl ()` and `Ipv6MulticastRoute::GetOutputTtl ()` have been modified to return a `std::map` of interface IDs and TTLs for the route.

### Changed behavior

* If the data inside the TCP buffer is less than the available window, TCP tries to ask for more data to the application, in the hope of filling the usable transmission window. In some cases, this change allows sending bigger packets than the previous versions, optimizing the transmission.
* In TCP, the ACK is now processed before invoking any routine that deals with the segment sending, except in case of retransmissions.

## Changes from ns-3.9 to ns-3.10

### Changes to build system

* **Regression tests are no longer run using waf**

  All regression testing is now being done in `test.py`. As a result, a separate reference trace repository is no longer needed to perform regression tests. Tests that require comparison against known good traces can still be run from test.py. The `--regression` option for `waf` has been removed. However, the `-r` option to `download.py` has been kept to allow users to fetch older revisions of ns-3 that contain these traces.

* **Documentation converted to Sphinx**

  Project documentation (manual, tutorial, and testing) have been converted to Sphinx from the GNU Texinfo markup format.

### New API

* **Pyviz visualizer**

  A Python-based visualizer called pyviz is now integrated with ns-3. For Python simulations, there is an API to start the visualizer. You have to import the visualizer module, and call `visualizer.start()` instead of `ns3.Simulator.Run()`. For C++ simulations, there is no API. For C++ simulations (but also works for Python ones) you need to set the GlobalValue `SimulatorImplementationType` to `ns3::VisualSimulatorImpl`. This can be set from the command-line, for example (add the `--SimulatorImplementationType=ns3::VisualSimulatorImpl` option), or via the waf option `--visualizer`, in addition to the usual `--run` option to run programs.

* **WaypointMobility attributes**

  Two attributes were added to `WaypointMobility` model: `LazyNotify` and `InitialPositionIs` Waypoint. See [RELEASE_NOTES.md](RELEASE_NOTES.md) for details.

* **802.11g rates for ERP-OFDM added**

  New WifiModes of the form ErpOfdmRatexxMbps, where xx is the rate in Mbps (6, 9, 12, 18, 24, 36, 48, 54), are available for 802.11g. More details are in the [RELEASE_NOTES.md](RELEASE_NOTES.md).

* **Socket::GetSocketType ()**

  This is analogous to `getsockopt(SO_TYPE)`. `ipv4-raw-socket`, `ipv6-raw-socket`, and `packet-socket` return `NS3_SOCK_RAW`. tcp-socket and nsc-tcp-socket return `NS3_SOCK_STREAM`. `udp-socket` returns `NS3_SOCK_DGRAM`.

* **BulkSendApplication**

  Sends data as fast as possible up to MaxBytes or unlimited if MaxBytes is zero. Think OnOff, but without the `off` and without the variable data rate. This application only works with `NS3_SOCK_STREAM` and `NS3_SOCK_SEQPACKET` sockets, for example TCP sockets and not UDP sockets. A helper class exists to facilitate creating `BulkSendApplications`. The API for the helper class is similar to existing application helper classes, for example, OnOff.

* **Rakhmatov Vrudhula non-linear battery model**

  New class and helper for this battery model.

* **Print IPv4 routing tables**

  New class methods and helpers for printing IPv4 routing tables to an output stream.

* **Destination-Sequenced Distance Vector (DSDV) routing protocol**

  Derives from `Ipv4RoutingProtocol` and contains a `DsdvHelper` class.

* **3GPP Long Term Evolution (LTE) models**

  More details are in the [RELEASE_NOTES.md](RELEASE_NOTES.md).

### Changes to existing API

* **Consolidation of Wi-Fi MAC high functionality**

  Wi-Fi MAC high classes have been reorganised in attempt to consolidate shared functionality into a single class. This new class is `RegularWifiMac`, and it derives from the abstract `WifiMac`, and is parent of `AdhocWifiMac`, `StaWifiMac`, `ApWifiMac`, and `MeshWifiInterfaceMac`. The QoS and non-QoS class variants are no longer, with a `RegularWifiMac` attribute `QosSupported` allowing selection between these two modes of operation. `QosWifiMacHelper` and `NqosWifiMacHelper` continue to work as previously, with a behind-the-scenes manipulation of the afore-mentioned attribute.

* **New TCP architecture**

  `TcpSocketImpl` was replaced by a new base class `TcpSocketBase` and several subclasses implementing different congestion control. From a user-level API perspective, the main change is that a new attribute `SocketType` is available in `TcpL4Protocol`, to which a `TypeIdValue` of a specific Tcp variant can be passed. In the same class, the attribute `RttEstimatorFactory` was also renamed `RttEstimatorType` since it now takes a `TypeIdValue` instead of an `ObjectFactoryValue`. In most cases, however, no change to existing user programs should be needed.

### Changed behavior

* **EmuNetDevice uses DIX instead of LLC encapsulation by default**

  bug 984 in ns-3 tracker: real devices don't usually understand LLC/SNAP so the default of DIX makes more sense.

* **TCP defaults to NewReno congestion control**

  As part of the TCP socket refactoring, a new TCP implementation provides slightly different behavior than the previous TcpSocketImpl that provided only fast retransmit. The default behavior now is NewReno which provides fast retransmit and fast recovery with window inflation during recovery.

## Changes from ns-3.8 to ns-3.9

### Changes to build system

* None for this release.

### New API

* **Wifi set block ack threshold:** Two methods for setting block ack parameters for a specific access class:

  ```cpp
  void QosWifiMacHelper::SetBlockAckThresholdForAc (enum AccessClass accessClass, uint8_t threshold);
  void QosWifiMacHelper::SetBlockAckInactivityTimeoutForAc (enum AccessClass accessClass, uint16_t timeout);
  ```

* **Receive List Error Model:** Another basic error model that allows the user to specify a list of received packets that should be errored. The list corresponds not to the packet UID but to the sequence of received packets as observed by the error model. See src/common/error-model.h
* **Respond to interface events:** New attribute for Ipv4GlobalRouting, `RespondToInterfaceEvents`, which when enabled, will cause global routes to be recomputed upon any interface or address notification event from IPv4.
* **Generic sequence number:** New generic sequence number class to easily handle comparison, subtraction, etc. for sequence numbers. To use it you need to supply two fundamental types as template parameters: `NUMERIC_TYPE` and `SIGNED_TYPE`. For instance, `SequenceNumber<uint32_t, int32_t>` gives you a 32-bit sequence number, while `SequenceNumber<uint16_t, int16_t>` is a 16-bit one. For your convenience, these are typedef'ed as SequenceNumber32 and SequenceNumber16, respectively.
* **Broadcast socket option:** New Socket methods `SetAllowBroadcast` and `GetAllowBroadcast` add to NS-3 Socket's the equivalent to the POSIX `SO_BROADCAST` socket option (setsockopt/getsockopt). Starting from this NS-3 version, IPv4 sockets do not allow us to send packets to broadcast destinations by default; `SetAllowBroadcast` must be called beforehand if we wish to send broadcast packets.
* **Deliver of packet ancillary information to sockets:** A method to deliver ancillary information to the socket interface (fixed in bug 671):

  ```cpp
  void Socket::SetRecvPktInfo (bool flag);
  ```

### Changes to existing API

* **Changes to construction and naming of Wi-Fi transmit rates:** A reorganisation of the construction of Wi-Fi transmit rates has been undertaken with the aim of simplifying the task of supporting further IEEE 802.11 PHYs. This work has been completed under the auspices of Bug 871. From the viewpoint of simulation scripts not part of the ns-3 distribution, the key change is that WifiMode names of the form `wifi_x_n_mbs` are now invalid. Names now take the form `_Cccc_Rate_n_Mbps[BW_b_MHz]`, where `_n_` is the root bitrate in megabits-per-second as before (with only significant figures included, and an underscore replacing any decimal point), and `_Cccc_` is a representation of the Modulation Class as defined in Table 9-2 of IEEE Std. 802.11-2007. Currently-supported options for `_Cccc_` are `_Ofdm_and_Dsss_`. For modulation classes where optional reduced-bandwidth transmission is possible, this is captured in the final part of the form above, with `_b_` specifying the nominal signal bandwidth in megahertz.
* **Consolidation of classes support Wi-Fi Information Elements:** When the `mesh` module was introduced it added a class hierarchy for modelling of the various Information Elements that were required. In this release, this class hierarchy has extended by moving the base classes (WifiInformationElement and WifiInformationElementVector) into the `wifi` module. This change is intended to ease the addition of support for modelling of further Wi-Fi functionality.
* **Changed for `{Ipv4,Ipv6}PacketInfoTag` delivery:** In order to deliver ancillary information to the socket interface (fixed in bug 671), `Ipv4PacketInfoTag` and `Ipv6PacketInfoTag` are implemented. For the delivery of this information, the following changes are made into existing class. In `Ipv4EndPoint` class,

  ```cpp
  - void SetRxCallback (Callback<void, Ptr<Packet>, Ipv4Address, Ipv4Address, uint16_t> callback);
  + void SetRxCallback (Callback<void, Ptr<Packet>, Ipv4Header, uint16_t, Ptr<Ipv4Interface>> callback);

  - void ForwardUp (Ptr<Packet> p, Ipv4Address saddr, Ipv4Address daddr, uint16_t sport);
  + void ForwardUp (Ptr<Packet> p, const Ipv4Header& header, uint16_t sport, Ptr<Ipv4Interface> incomingInterface);
  ```

  In `Ipv4L4Protocol` class,

  ```cpp
  virtual enum RxStatus Receive (Ptr<Packet> p,
  -                              Ipv4Address const &source,
  -                              Ipv4Address const &destination,
  +                              Ipv4Header const &header,
                                 Ptr<Ipv4Interface> incomingInterface) = 0;

  - Ipv4RawSocketImpl::ForwardUp (Ptr<const Packet> p, Ipv4Header ipHeader, Ptr<NetDevice> device);
  + Ipv4RawSocketImpl::ForwardUp (Ptr<const Packet> p, Ipv4Header ipHeader, Ptr<Ipv4Interface> incomingInterface);

  - NscTcpSocketImpl::ForwardUp (Ptr<Packet> packet, Ipv4Address saddr, Ipv4Address daddr, uint16_t port);
  + NscTcpSocketImpl::ForwardUp (Ptr<Packet> packet, Ipv4Header header, uint16_t port,
  +                              Ptr<Ipv4Interface> incomingInterface);

  - TcpSocketImpl::ForwardUp (Ptr<Packet> packet, Ipv4Address saddr, Ipv4Address daddr, uint16_t port);
  + TcpSocketImpl::ForwardUp (Ptr<Packet> packet, Ipv4Header header, uint16_t port,
  +                           Ptr<Ipv4Interface> incomingInterface);

  - UdpSocketImpl::ForwardUp (Ptr<Packet> packet, Ipv4Address saddr, Ipv4Address daddr, uint16_t port);
  + UdpSocketImpl::ForwardUp (Ptr<Packet> packet, Ipv4Header header, uint16_t port,
  +                           Ptr<Ipv4Interface> incomingInterface);
  ```

* The method `OutputStreamWrapper::SetStream (std::ostream *ostream)` was removed.

### Changed behavior

* **Queue trace behavior during Enqueue changed:** The behavior of the Enqueue trace source has been changed to be more intuitive and to agree with documentation. Enqueue and Drop events in src/node/queue.cc are now mutually exclusive. In the past, the meaning of an Enqueue event was that the Queue Enqueue operation was being attempted; and this could be followed by a Drop event if the Queue was full. The new behavior is such that a packet is either Enqueue'd successfully or Drop'ped.
* **Drop trace logged for Ipv4/6 forwarding failure:** Fixed bug 861; this will add ascii traces (drops) in Ipv4 and Ipv6 traces for forwarding failures
* **Changed default WiFi error rate model for OFDM modulation types:** Adopted more conservative ErrorRateModel for OFDM modulation types (a/g). This will require 4 to 5 more dB of received power to get similar results as before, so users may observe a reduced WiFi range when using the defaults. See tracker issue 944 for more details.

## Changes from ns-3.7 to ns-3.8

### Changes to build system

* None for this release.

### New API

* **Matrix propagation loss model:** This radio propagation model uses a two-dimensional matrix of path loss indexed by source and destination nodes.
* **WiMAX net device**: The developed WiMAX model attempts to provide an accurate MAC and PHY level implementation of the 802.16 specification with the Point-to-Multipoint (PMP) mode and the WirelessMAN-OFDM PHY layer. By adding WimaxNetDevice objects to ns-3 nodes, one can create models of 802.16-based networks. The source code for the WiMAX models lives in the directory src/devices/wimax. The model is mainly composed of three layers:
  * The convergence sublayer (CS)
  * The MAC Common Part Sublayer (MAC-CPS)
  * The Physical layerThe main way that users who write simulation scripts will typically interact with the Wimax models is through the helper API and through the publicly visible attributes of the model. The helper API is defined in src/helper/wimax-helper.{cc,h}. Three examples containing some code that shows how to setup a 802.16 network are located under examples/wimax/
* **MPI Interface for distributed simulation:** Enables access to necessary MPI information such as MPI rank and size.
* **Point-to-point remote channel:** Enables point-to-point connection between net-devices on different simulators, for use with distributed simulation.
* **GetSystemId in simulator:** For use with distributed simulation, GetSystemId returns zero by non-distributed simulators. For the distributed simulator, it returns the MPI rank.
* **Enhancements to src/core/random-variable.cc/h:** New Zeta random variable generator. The Zeta random distribution is tightly related to the Zipf distribution (already in ns-3.7). See the documentation, especially because sometimes the Zeta distribution is called Zipf and vice-versa. Here we conform to the Wikipedia naming convention, i.e., Zipf is bounded while Zeta isn't.
* **Two-ray ground propagation loss model:** Calculates the crossover distance under which Friis is used. The antenna height is set to the nodes z coordinate, but can be added to using the model parameter SetHeightAboveZ, which will affect ALL stations
* **Pareto random variable** has two new constructors to specify scale and shape:

  ```cpp
  ParetoVariable (std::pair params);
  ParetoVariable (std::pair params, double b);
  ```

### Changes to existing API

* **Tracing Helpers**: The organization of helpers for both pcap and ascii tracing, in devices and protocols, has been reworked. Instead of each device and protocol helper re-implementing trace enable methods, classes have been developed to implement user-level tracing in a consistent way; and device and protocol helpers use those classes to provide tracing functionality.

  In addition to consistent operation across all helpers, the object name service has been integrated into the trace file naming scheme. The internet stack helper has been extensively massaged to make it easier to manage traces originating from protocols. It used to be the case that there was essentially no opportunity to filter tracing on interfaces, and resulting trace file names collided with those created by devices. File names are now disambiguated and one can enable traces on a protocol/interface basis analogously to the node/device granularity of device-based helpers.

  The primary user-visible results of this change are that trace-related functions have been changed from static functions to method calls; and a new object has been developed to hold streams for ascii traces.

  New functionality is present for ascii traces. It is now possible to create multiple ascii trace files automatically just as was possible for pcap trace files.

  The implementation of the helper code has been designed also to provide functionality to make it easier for sophisticated users to hook traces of various kinds and write results to (file) streams.

  Before:

  ```cpp
  CsmaHelper::EnablePcapAll ();

  std::ofstream ascii;
  ascii.open ("csma-one-subnet.tr", std::ios_base::binary | std::ios_base::out);
  CsmaHelper::EnableAsciiAll (ascii);

  InternetStackHelper::EnableAsciiAll (ascii);
  ```

  After:

  ```cpp
  CsmaHelper csmaHelper;
  InternetStackHelper stack;
  csmaHelper.EnablePcapAll ();

  AsciiTraceHelper ascii;
  csma.EnableAsciiAll (ascii.CreateFileStream ("csma-one-subnet.tr"));

  stack.EnableAsciiIpv4All (stream);
  ```

* **Serialization and Deserialization** in buffer, nix-vector, packet-metadata, and packet has been modified to use raw character buffers, rather than the Buffer class

  ```cpp
  + uint32_t Buffer::GetSerializedSize (void) const;
  + uint32_t Buffer::Serialize (uint8_t* buffer, uint32_t maxSize) const;
  + uint32_t Buffer::Deserialize (uint8_t* buffer, uint32_t size);

  - void NixVector::Serialize (Buffer::Iterator i, uint32_t size) const;
  + uint32_t NixVector::Serialize (uint32_t* buffer, uint32_t maxSize) const;
  - uint32_t NixVector::Deserialize (Buffer::Iterator i);
  + uint32_t NixVector::Deserialize (uint32_t* buffer, uint32_t size);

  - void PacketMetadata::Serialize (Buffer::Iterator i, uint32_t size) const;
  + uint32_t PacketMetadata::Serialize (uint8_t* buffer, uint32_t maxSize) const;
  - uint32_t PacketMetadata::Deserialize (Buffer::Iterator i);
  + uint32_t PacketMetadata::Deserialize (uint8_t* buffer, uint32_t size);

  + uint32_t Packet::GetSerializedSize (void) const;
  - Buffer Packet::Serialize (void) const;
  + uint32_t Packet::Serialize (uint8_t* buffer, uint32_t maxSize) const;
  - void Packet::Deserialize (Buffer buffer);
  + Packet::Packet (uint8_t const* buffer, uint32_t size, bool magic);
  ```

* **PacketMetadata uid** has been changed to a 64-bit value. The lower 32 bits give the uid, while the upper 32-bits give the MPI rank for distributed simulations. For non-distributed simulations, the upper 32 bits are simply zero.

  ```cpp
  - inline PacketMetadata (uint32_t uid, uint32_t size);
  + inline PacketMetadata (uint64_t uid, uint32_t size);
  - uint32_t GetUid (void) const;
  + uint64_t GetUid (void) const;
  - PacketMetadata::PacketMetadata (uint32_t uid, uint32_t size);
  + PacketMetadata::PacketMetadata (uint64_t uid, uint32_t size);
  - uint32_t Packet::GetUid (void) const;
  + uint64_t Packet::GetUid (void) const;
  ```

* **Moved propagation models** from `src/devices/wifi` to `src/common`
* **Moved Mtu attribute from base class NetDevice** This attribute is now found in all NetDevice subclasses.

### Changed behavior

* None for this release.

## Changes from ns-3.6 to ns-3.7

### Changes to build system

* None for this release.

### New API

* **Equal-cost multipath for global routing:** Enables quagga's equal cost multipath for Ipv4GlobalRouting, and adds an attribute that can enable it with random packet distribution policy across equal cost routes.
* **Binding sockets to devices:** A method analogous to a `SO_BINDTODEVICE` socket option has been introduced to class Socket:

  ```cpp
  virtual void Socket::BindToNetDevice (Ptr<NetDevice> netdevice);
  ```

* **Simulator event contexts**: The Simulator API now keeps track of a per-event `context` (a 32bit integer which, by convention identifies a node by its id). `Simulator::GetContext` returns the context of the currently-executing event while `Simulator::ScheduleWithContext` creates an event with a context different from the execution context of the caller. This API is used by the ns-3 logging system to report the execution context of each log line.
* `Object::DoStart`: Users who need to complete their object setup at the start of a simulation can override this virtual method, perform their adhoc setup, and then, must chain up to their parent.
* **Ad hoc On-Demand Distance Vector (AODV)** routing model, [RFC 3561](http://www.ietf.org/rfc/rfc3561.txt)
* `Ipv4::IsDestinationAddress (Ipv4Address address, uint32_t iif)` Method added to support checks of whether a destination address should be accepted as one of the host's own addresses. RFC 1122 Strong/Weak end system behavior can be changed with a new attribute (WeakEsModel) in class Ipv4.
* **Net-anim interface**: Provides an interface to net-anim, a network animator for point-to-point links in ns-3. The interface generates a custom trace file for use with the NetAnim program.
* **Topology Helpers**: New topology helpers have been introduced including PointToPointStarHelper, PointToPointDumbbellHelper, PointToPointGridHelper, and CsmaStarHelper.
* **IPv6 extensions support**: Provides API to add IPv6 extensions and options. Two examples (fragmentation and loose routing) are available.

### Changes to existing API

* `Ipv4RoutingProtocol::RouteOutput` no longer takes an outgoing interface index but instead takes an outgoing device pointer; this affects all subclasses of Ipv4RoutingProtocol.

  ```cpp
  - virtual Ptr<Ipv4Route> RouteOutput (Ptr<Packet> p, const Ipv4Header &header, uint32_t oif, Socket::SocketErrno &sockerr) = 0;
  + virtual Ptr<Ipv4Route> RouteOutput (Ptr<Packet> p, const Ipv4Header &header, Ptr<NetDevice> oif, Socket::SocketErrno &sockerr) = 0;
  ```

* `Ipv6RoutingProtocol::RouteOutput` no longer takes an outgoing interface index but instead takes an outgoing device pointer; this affects all subclasses of Ipv6RoutingProtocol.

  ```cpp
  - virtual Ptr<Ipv6Route> RouteOutput (Ptr<Packet> p, const Ipv6Header &header, uint32_t oif, Socket::SocketErrno &sockerr) = 0;
  + virtual Ptr<Ipv6Route> RouteOutput (Ptr<Packet> p, const Ipv6Header &header, Ptr<NetDevice> oif, Socket::SocketErrno &sockerr) = 0;
  ```

* `Application::Start` and `Application::Stop` have been renamed to `Application::SetStartTime` and `Application::SetStopTime`.
* `Channel::Send`: this method does not really exist but each subclass of the Channel base class must implement a similar method which sends a packet from a node to another node. Users must now use Simulator::ScheduleWithContext instead of Simulator::Schedule to schedule the reception event on a remote node.

  For example, before:

  ```cpp
    void
    SimpleChannel::Send (Ptr<Packet> p, uint16_t protocol,
                         Mac48Address to, Mac48Address from,
                         Ptr<SimpleNetDevice> sender)
    {
      for (std::vector<Ptr<SimpleNetDevice>>::const_iterator i = m_devices.begin (); i != m_devices.end (); ++i)
        {
          Ptr<SimpleNetDevice> tmp = *i;
          if (tmp == sender)
            {
              continue;
            }
          Simulator::ScheduleNow (&SimpleNetDevice::Receive, tmp, p->Copy (), protocol, to, from);
        }
    }
    ```

    After:

    ```cpp
    void
    SimpleChannel::Send (Ptr<Packet> p, uint16_t protocol,
                         Mac48Address to, Mac48Address from,
                         Ptr<SimpleNetDevice> sender)
    {
      for (std::vector<Ptr<SimpleNetDevice>>::const_iterator i = m_devices.begin (); i != m_devices.end (); ++i)
        {
          Ptr<SimpleNetDevice> tmp = *i;
          if (tmp == sender)
            {
              continue;
            }
          Simulator::ScheduleWithContext (tmp->GetNode ()->GetId (), Seconds (0),
                                          &SimpleNetDevice::Receive, tmp, p->Copy (), protocol, to, from);
        }
    }
    ```

* `Simulator::SetScheduler`: this method now takes an ObjectFactory instead of an object pointer directly. Existing callers can trivially be updated to use this new method.

  Before:

  ```cpp
  Ptr<Scheduler> sched = CreateObject<ListScheduler> ();
  Simulator::SetScheduler (sched);
  ```

  After:

  ```cpp
  ObjectFactory sched;
  sched.SetTypeId ("ns3::ListScheduler");
  Simulator::SetScheduler (sched);
  ```

* Extensions to IPv4 `Ping` application: verbose output and the ability to configure different ping sizes and time intervals (via new attributes)
* **Topology Helpers**: Previously, topology helpers such as a point-to-point star existed in the PointToPointHelper class in the form of a method (ex: PointToPointHelper::InstallStar). These topology helpers have been pulled out of the specific helper classes and created as separate classes. Several different topology helper classes now exist including PointToPointStarHelper, PointToPointGridHelper, PointToPointDumbbellHelper, and CsmaStarHelper. For example, a user wishes to create a point-to-point star network:

  Before:

  ```cpp
  NodeContainer hubNode;
  NodeContainer spokeNodes;
  hubNode.Create (1);
  Ptr<Node> hub = hubNode.Get (0);
  spokeNodes.Create (nNodes - 1);

  PointToPointHelper pointToPoint;
  pointToPoint.SetDeviceAttribute ("DataRate", StringValue ("5Mbps"));
  pointToPoint.SetChannelAttribute ("Delay", StringValue ("2ms"));
  NetDeviceContainer hubDevices, spokeDevices;
  pointToPoint.InstallStar (hubNode.Get (0), spokeNodes, hubDevices, spokeDevices);
  ```

  After:

  ```cpp
  PointToPointHelper pointToPoint;
  pointToPoint.SetDeviceAttribute ("DataRate", StringValue ("5Mbps"));
  pointToPoint.SetChannelAttribute ("Delay", StringValue ("2ms"));
  PointToPointStarHelper star (nSpokes, pointToPoint);
  ```

### Changed behavior

* Changed default value of YansWifiPhy::EnergyDetectionThreshold from -140.0 dBm to -96.0 dBm. Changed default value of YansWifiPhy::CcaModelThreshold from -140.0 dBm to -99.0 dBm. Rationale can be found [here](http://www.nsnam.org/bugzilla/show_bug.cgi?id=689).
* Default TTL of IPv4 broadcast datagrams changed from 1 to 64.
* Changed DcfManager::UpdateBackoff (): using flooring instead of rounding in calculation of remaining slots. [See bug 695.](http://www.nsnam.org/bugzilla/show_bug.cgi?id=695)

## Changes from ns-3.5 to ns-3.6

### Changes to build system

* **A new test framework is provided with ns-3.6 that primarilay runs outside waf**
  `./waf check` now runs the new unit tests of the core part of ns-3.6. In order to run the complete test package, use `./test.py` which is documented in a new manual -- find it in `./doc/testing`. `./waf check` no longer generates the introspected Doxygen. Now use `./waf doxygen` to do this and generate the Doxygen documentation in one step.

### New API

* **Longest prefix match, support for metrics, for `Ipv4StaticRouting` and `Ipv6StaticRouting`**
  * When performing route lookup, first match for longest prefix, and then based on metrics (default metric = 0). If metrics are equal, most recent addition is picked. Extends API for support of metrics but preserves backward compatibility. One small change is that the default route is no longer stored as index 0 route in the host route table so GetDefaultRoute () must be used.

* **Route injection for global routing**
  * Add ability to inject and withdraw routes to `Ipv4GlobalRouting`. This allows a user to insert a route and have it redistributed like an OSPF external LSA to the rest of the topology.

* **Athstats**
  * New classes `AthstatsWifiTraceSink` and `AthstatsHelper`.

* **WifiRemoteStationManager**
  * New trace sources exported by `WifiRemoteStationManager`: `MacTxRtsFailed`, `MacTxDataFailed`, `MacTxFinalRtsFailed` and `MacTxFinalDataFailed`.

* **IPv6 additions**

  Add an IPv6 protocol and ICMPv6 capability.

  * new classes `Ipv6`, `Ipv6Interface`, `Ipv6L3Protocol`, `Ipv6L4Protocol`
  * `Ipv6RawSocket` (no UDP or TCP capability yet)
  * a set of classes to implement Icmpv6, including neighbor discovery, router solicitation, DAD
  * new applications `Ping6` and `Radvd`
  * routing objects `Ipv6Route` and `Ipv6MulticastRoute`
  * routing protocols `Ipv6ListRouting` and `Ipv6StaticRouting`
  * examples: `icmpv6-redirect.cc`, `ping6.cc`, `radvd.cc`, `radvd-two-prefix.cc`, `simple-routing-ping6.cc`

* **Wireless Mesh Networking models**

  * General multi-interface mesh stack infrastructure (devices/mesh module).
  * IEEE 802.11s (Draft 3.0) model including Peering Management Protocol and HWMP.
  * Forwarding Layer for Meshing (FLAME) protocol.

* **802.11 enhancements**
  * 10MHz and 5MHz channel width supported by 802.11a model (Ramon Bauza and Kirill Andreev).
  * Channel switching support. `YansWifiPhy` can now switch among different channels (Ramon Bauza and Pavel Boyko).

* **Nix-vector Routing**
  * Add nix-vector routing protocol
  * new helper class `Ipv4NixVectorHelper`
  * examples: `nix-simple.cc`, `nms-p2p-nix.cc`

* **New Test Framework**
  * Add `TestCase`, `TestSuite` classes
  * examples: `src/core/names-test-suite.cc`, `src/core/random-number-test-suite.cc`, `src/test/ns3tcp/ns3tcp-cwnd-test-suite.cc`

### Changes to existing API

* **InterferenceHelper**
  * The method `InterferenceHelper::CalculateTxDuration (uint32_t size, WifiMode payloadMode, WifiPreamble preamble)` has been made static, so that the frame duration depends only on the characteristics of the frame (i.e., the function parameters) and not on the particular standard which is used by the receiving PHY. This makes it now possible to correctly calculate the duration of incoming frames in scenarios in which devices using different PHY configurations coexist in the same channel (e.g., a BSS using short preamble and another BSS using long preamble).

  * The following member methods have been added to `InterferenceHelper`:

  ```cpp
  static WifiMode GetPlcpHeaderMode (WifiMode, WifiPreamble);
  static uint32_t GetPlcpHeaderDurationMicroSeconds (WifiMode, WifiPreamble);
  static uint32_t GetPlcpPreambleDurationMicroSeconds (WifiMode, WifiPreamble);
  static uint32_t GetPayloadDurationMicroSeconds (size, WifiMode);
  ```

  The following member methods have been removed from `InterferenceHelper`:

  ```cpp
  void Configure80211aParameters (void);
  void Configure80211bParameters (void);
  void Configure80211_10MhzParameters (void);
  void Configure80211_5MhzParameters (void);
  ```

* **WifiMode**

  `WifiMode` now has a `WifiPhyStandard` attribute which identifies the standard the WifiMode belongs to. To properly set this attribute when creating a new WifiMode, it is now required to explicitly pass a WifiPhyStandard parameter to all `WifiModeFactory::CreateXXXX ()` methods. The `WifiPhyStandard` value of an existing `WifiMode` can be retrieved using the new method `WifiMode::GetStandard ()`.

* **NetDevice**

  In order to have multiple link change callback in NetDevice (i.e. to flush ARP and IPv6 neighbor discovery caches), the following member method has been renamed:

  ```cpp
  - virtual void SetLinkChangeCallback (Callback<void> callback);
  + virtual void AddLinkChangeCallback (Callback<void> callback);
  ```

  Now each NetDevice subclasses have a `TracedCallback<>` object (list of callbacks) instead of `Callback<void>` ones.

## Changes from ns-3.4 to ns-3.5

### Changes to build system

* None for this release.

### New API

* **YansWifiPhyHelper supporting radiotap and prism PCAP output**

  The newly supported pcap formats can be adopted by calling the following new method of `YansWifiPhyHelper`:

  ```cpp
  void SetPcapFormat (enum PcapFormat format);
  ```

  where format is one of `PCAP_FORMAT_80211_RADIOTAP`, `PCAP_FORMAT_80211_PRISM` or `PCAP_FORMAT_80211`. By default, `PCAP_FORMAT_80211` is used, so the default PCAP format is the same as before.

* **attributes for class Ipv4**

  class Ipv4 now contains attributes in `ipv4.cc`; the first one is called `IpForward` that will enable/disable Ipv4 forwarding.

* **packet tags**

  class `Packet` now contains `AddPacketTag`, `RemovePacketTag` and `PeekPacketTag` which can be used to attach a tag to a packet, as opposed to the old AddTag method which attached a tag to a set of bytes. The main semantic difference is in how these tags behave in the presence of fragmentation and reassembly.

### Changes to existing API

* **Ipv4Interface::GetMtu () deleted**

  The `Ipv4Interface` API is private to internet-stack module; this method was just a pass-through to `GetDevice ()->GetMtu ()`.

* **GlobalRouteManager::PopulateRoutingTables () and RecomputeRoutingTables () are deprecated**

  This API has been moved to the helper API and the above functions will be removed in ns-3.6. The new API is:

  ```cpp
  Ipv4GlobalRoutingHelper::PopulateRoutingTables ();
  Ipv4GlobalRoutingHelper::RecomputeRoutingTables ();
  ```

  Additionally, these low-level functions in `GlobalRouteManager` are now public, allowing more API flexibility at the low level ns-3 API:

  ```cpp
  GlobalRouteManager::DeleteGlobalRoutes ();
  GlobalRouteManager::BuildGlobalRoutingDatabase ();
  GlobalRouteManager::InitializeRoutes ();
  ```

* **CalcChecksum attribute changes**

  Four IPv4 `CalcChecksum` attributes (which enable the computation of checksums that are disabled by default) have been collapsed into one global value in class Node. These four calls:

  ```cpp
  Config::SetDefault ("ns3::Ipv4L3Protocol::CalcChecksum", BooleanValue (true));
  Config::SetDefault ("ns3::Icmpv4L4Protocol::CalcChecksum", BooleanValue (true));
  Config::SetDefault ("ns3::TcpL4Protocol::CalcChecksum", BooleanValue (true));
  Config::SetDefault ("ns3::UdpL4Protocol::CalcChecksum", BooleanValue (true));
  ```

  are replaced by one call to:

  ```cpp
  GlobalValue::Bind ("ChecksumEnabled", BooleanValue (true));
  ```

* **CreateObject changes**

  `CreateObject` is now able to construct objects with a non-default constructor. If you used to pass attribute lists to `CreateObject`, you must now use `CreateObjectWithAttributes`.

* **packet byte tags renaming**
  * `Packet::AddTag` to `Packet::AddByteTag`
  * `Packet::FindFirstMatchingTag` to `Packet::FindFirstMatchingByteTag`
  * `Packet::RemoveAllTags` to `Packet::RemoveAllByteTags`
  * `Packet::PrintTags` to `Packet::PrintByteTags`
  * `Packet::GetTagIterator` to `Packet::GetByteTagIterator`

* **`YansWifiPhyHelper::EnablePcap*` methods not static any more**

  To accommodate the possibility of configuring the PCAP format used for wifi promiscuous mode traces, several methods of `YansWifiPhyHelper` had to be made non-static:

  ```cpp
  -  static void EnablePcap (std::string filename, uint32_t nodeid, uint32_t deviceid);
  +         void EnablePcap (std::string filename, uint32_t nodeid, uint32_t deviceid);
  - static void EnablePcap (std::string filename, Ptr<NetDevice> nd);
  +        void EnablePcap (std::string filename, Ptr<NetDevice> nd);
  - static void EnablePcap (std::string filename, std::string ndName);
  +        void EnablePcap (std::string filename, std::string ndName);
  - static void EnablePcap (std::string filename, NetDeviceContainer d);
  +        void EnablePcap (std::string filename, NetDeviceContainer d);
  - static void EnablePcap (std::string filename, NodeContainer n);
  +        void EnablePcap (std::string filename, NodeContainer n);
  - static void EnablePcapAll (std::string filename);
  +        void EnablePcapAll (std::string filename);
  ```

* **Wifi Promisc Sniff interface modified**

  To accommodate support for the radiotap and prism headers in PCAP traces, the interface for promiscuos mode sniff in the wifi device was changed. The new implementation was heavily inspired by the way the madwifi driver handles monitor mode. A distinction between TX and RX events is introduced, to account for the fact that different information is to be put in the radiotap/prism header (e.g., RSSI and noise make sense only for RX packets). The following are the relevant modifications to the WifiPhy class:

  ```cpp
  - void NotifyPromiscSniff (Ptr<const Packet> packet);
  + void NotifyPromiscSniffRx (Ptr<const Packet> packet, uint16_t channelFreqMhz, uint32_t rate, bool isShortPreamble, double signalDbm, double noiseDbm);
  + void NotifyPromiscSniffTx (Ptr<const Packet> packet, uint16_t channelFreqMhz, uint32_t rate, bool isShortPreamble);
  - TracedCallback<Ptr<const Packet>> m_phyPromiscSnifferTrace;
  + TracedCallback<Ptr<const Packet>, uint16_t, uint32_t, bool, double, double> m_phyPromiscSniffRxTrace;
  + TracedCallback<Ptr<const Packet>, uint16_t, uint32_t, bool> m_phyPromiscSniffTxTrace;
  ```

  The above mentioned callbacks are expected to be used to call the following method to write Wifi PCAP traces in promiscuous mode:

  ```cpp
  + void WriteWifiMonitorPacket(Ptr<const Packet> packet, uint16_t channelFreqMhz, uint32_t rate, bool isShortPreamble, bool isTx, double signalDbm, double noiseDbm);
  ```

  In the above method, the isTx parameter is to be used to differentiate between TX and RX packets. For an example of how to implement these callbacks, see the implementation of PcapSniffTxEvent and PcapSniffRxEvent in `src/helper/yans-wifi-helper.cc`

* **Routing decoupled from class Ipv4**

  All calls of the form `Ipv4::AddHostRouteTo ()` etc. (i.e. to add static routes, both unicast and multicast) have been moved to a new class Ipv4StaticRouting. In addition, class Ipv4 now holds only one possible routing protocol; the previous way to add routing protocols (by ordered list of priority) has been moved to a new class Ipv4ListRouting. Class Ipv4 has a new minimal routing API (just to set and get the routing protocol):

  ```cpp
  - virtual void AddRoutingProtocol (Ptr<Ipv4RoutingProtocol> routingProtocol, int16_t priority) = 0;
  + virtual void SetRoutingProtocol (Ptr<Ipv4RoutingProtocol> routingProtocol) = 0;
  + virtual Ptr<Ipv4RoutingProtocol> GetRoutingProtocol (void) const = 0;
  ```

* **class Ipv4RoutingProtocol is refactored**

  The abstract base class `Ipv4RoutingProtocol` has been refactored to align with corresponding Linux Ipv4 routing architecture, and has been moved from `ipv4.h` to a new file `ipv4-routing-protocol.h`. The new methods (`RouteOutput ()` and `RouteInput ()`) are aligned with Linux `ip_route_output()` and `ip_route_input()`. However, the general nature of these calls (synchronous routing lookup for locally originated packets, and an asynchronous, callback-based lookup for forwarded packets) is still the same.

  ```cpp
  - typedef Callback<void, bool, const Ipv4Route&, Ptr<Packet>, const Ipv4Header&> RouteReplyCallback;
  + typedef Callback<void, Ptr<Ipv4Route>, Ptr<const Packet>, const Ipv4Header &> UnicastForwardCallback;
  + typedef Callback<void, Ptr<Ipv4MulticastRoute>, Ptr<const Packet>, const Ipv4Header &> MulticastForwardCallback;
  + typedef Callback<void, Ptr<const Packet>, const Ipv4Header &, uint32_t > LocalDeliverCallback;
  + typedef Callback<void, Ptr<const Packet>, const Ipv4Header &> ErrorCallback;
  - virtual bool RequestInterface (Ipv4Address destination, uint32_t& interface) = 0;
  + virtual Ptr<Ipv4Route> RouteOutput (Ptr<Packet> p, const Ipv4Header &header, uint32_t oif, Socket::SocketErrno &errno) = 0;
  - virtual bool RequestRoute (uint32_t interface,
  -                            const Ipv4Header &ipHeader,
  -                            Ptr<Packet> packet,
  -                            RouteReplyCallback routeReply) = 0;
  + virtual bool RouteInput (Ptr<const Packet> p, const Ipv4Header &header,
  +                          Ptr<const NetDevice> idev,
  +                          UnicastForwardCallback ucb, MulticastForwardCallback mcb,
  +                          LocalDeliverCallback lcb, ErrorCallback ecb) = 0;
  ```

* **previous class `Ipv4Route`, `Ipv4MulticastRoute` renamed; new classes with those same names added**

  The previous class `Ipv4Route` and `Ipv4MulticastRoute` are used by `Ipv4StaticRouting` and `Ipv4GlobalRouting` to record internal routing table entries, so they were renamed to class `Ipv4RoutingTableEntry` and `Ipv4MulticastRoutingTableEntry`, respectively. In their place, new class `Ipv4Route` and class `Ipv4MulticastRoute` have been added. These are reference-counted objects that are analogous to Linux struct rtable and struct `mfc_cache`, respectively, to achieve better compatibility with Linux routing architecture in the future.

* **class Ipv4 address-to-interface mapping functions changed**

  There was some general cleanup of functions that involve mappings from `Ipv4Address` to either `NetDevice` or Ipv4 interface index.

  ```cpp
  - virtual uint32_t FindInterfaceForAddr (Ipv4Address addr) const = 0;
  - virtual uint32_t FindInterfaceForAddr (Ipv4Address addr, Ipv4Mask mask) const = 0;
  + virtual int32_t GetInterfaceForAddress (Ipv4Address address) const = 0;
  + virtual int32_t GetInterfaceForPrefix (Ipv4Address address, Ipv4Mask mask) const = 0;
  - virtual int32_t FindInterfaceForDevice(Ptr<NetDevice> nd) const = 0;
  + virtual int32_t GetInterfaceForDevice (Ptr<const NetDevice> device) const = 0;
  - virtual Ipv4Address GetSourceAddress (Ipv4Address destination) const = 0;
  - virtual bool GetInterfaceForDestination (Ipv4Address dest,
  - virtual uint32_t GetInterfaceByAddress (Ipv4Address addr, Ipv4Mask mask = Ipv4Mask("255.255.255.255"));
  ```

* **class Ipv4 multicast join API deleted**

  The following methods are not really used in present form since IGMP is not being generated, so they have been removed (planned to be replaced by multicast socket-based calls in the future):

  ```cpp
  - virtual void JoinMulticastGroup (Ipv4Address origin, Ipv4Address group) = 0;
  - virtual void LeaveMulticastGroup (Ipv4Address origin, Ipv4Address group) = 0;
  ```

* **Deconflict `NetDevice::ifIndex` and `Ipv4::ifIndex` (bug 85).**

  All function parameters named `ifIndex` that refer to an Ipv4 interface are instead named `interface`.

  ```cpp
  - static const uint32_t Ipv4RoutingProtocol::IF_INDEX_ANY = 0xffffffff;
  + static const uint32_t Ipv4RoutingProtocol::INTERFACE_ANY = 0xffffffff;

  - bool Ipv4RoutingProtocol::RequestIfIndex (Ipv4Address destination, uint32_t& ifIndex);
  + bool Ipv4RoutingProtocol::RequestInterface (Ipv4Address destination, uint32_t& interface);

  // (N.B. this particular function is planned to be renamed to RouteOutput() in the
  // proposed IPv4 routing refactoring)

  - uint32_t Ipv4::GetIfIndexByAddress (Ipv4Address addr, Ipv4Mask mask);
  + int32_t Ipv4::GetInterfaceForAddress (Ipv4Address address, Ipv4Mask mask) const;

  - bool Ipv4::GetIfIndexForDestination (Ipv4Address dest, uint32_t &ifIndex) const;
  + bool Ipv4::GetInterfaceForDestination (Ipv4Address dest, uint32_t &interface) const;

  // (N.B. this function is not needed in the proposed Ipv4 routing refactoring)
  ```

* **Allow multiple IPv4 addresses to be assigned to an interface (bug 188)**
  * Add class Ipv4InterfaceAddress: This is a new class to resemble Linux's struct `in_ifaddr`. It holds IP addressing information, including mask, broadcast address, scope, whether primary or secondary, etc.

  ```cpp
  + virtual uint32_t AddAddress (uint32_t interface, Ipv4InterfaceAddress address) = 0;
  + virtual Ipv4InterfaceAddress GetAddress (uint32_t interface, uint32_t addressIndex) const = 0;
  + virtual uint32_t GetNAddresses (uint32_t interface) const = 0;
  ```

  * Regarding legacy API usage, typically where you once did the following, using the public Ipv4 class interface (e.g.):

  ```cpp
  ipv4A->SetAddress (ifIndexA, Ipv4Address ("172.16.1.1"));
  ipv4A->SetNetworkMask (ifIndexA, Ipv4Mask ("255.255.255.255"));
  ```

  you now do:

  ```cpp
  Ipv4InterfaceAddress ipv4IfAddrA = Ipv4InterfaceAddress (Ipv4Address ("172.16.1.1"), Ipv4Mask ("255.255.255.255"));
  ipv4A->AddAddress (ifIndexA, ipv4IfAddrA);
  ```

  * At the helper API level, one often gets an address from an interface container. We preserve the legacy `GetAddress (uint32_t i)` but it is documented that this will return only the first (address index 0) address on the interface, if there are multiple such addresses. We provide also an overloaded variant for the multi-address case:

  ```cpp
  Ipv4Address Ipv4InterfaceContainer::GetAddress (uint32_t i);
  + Ipv4Address Ipv4InterfaceContainer::GetAddress (uint32_t i, uint32_t j);
  ```

* **New WifiMacHelper objects**

  The type of wifi MAC is now set by two new specific helpers, `NqosWifiMacHelper` for non QoS MACs and `QosWifiMacHelper` for Qos MACs. They are passed as argument to `WifiHelper::Install` methods.

  ```cpp
  - void WifiHelper::SetMac (std::string type, std::string n0 = "", const AttributeValue &v0 = EmptyAttributeValue (), ...);

  - NetDeviceContainer WifiHelper::Install (const WifiPhyHelper &phyHelper, NodeContainer c) const;
  + NetDeviceContainer WifiHelper::Install (const WifiPhyHelper &phyHelper, const WifiMacHelper &macHelper, NodeContainer c) const;

  - NetDeviceContainer WifiHelper::Install (const WifiPhyHelper &phy, Ptr<Node> node) const;
  + NetDeviceContainer WifiHelper::Install (const WifiPhyHelper &phy, const WifiMacHelper &mac, Ptr<Node> node) const;

  - NetDeviceContainer WifiHelper::Install (const WifiPhyHelper &phy, std::string nodeName) const;
  + NetDeviceContainer WifiHelper::Install (const WifiPhyHelper &phy, const WifiMacHelper &mac, std::string nodeName) const;
  ```

  See `src/helper/nqos-wifi-mac-helper.h` and `src/helper/qos-wifi-mac-helper.h` for more details.

* **Remove `Mac48Address::IsMulticast`**

  This method was considered buggy and unsafe to call. Its replacement is `Mac48Address::IsGroup`.

### Changed behavior

* None for this release.

## Changes from ns-3.3 to ns-3.4

### Changes to build system

* A major option regarding the downloading and building of ns-3 has been added for ns-3.4 -- the ns-3-allinone feature. This allows a user to get the most common options for ns-3 downloaded and built with a minimum amount of trouble. See the ns-3 tutorial for a detailed explanation of how to use this new feature.
* The build system now runs build items in parallel by default. This includes the regression tests.

### New API

* XML support has been added to the ConfigStore in `src/contrib/config-store.cc`
* The ns-2 calendar queue scheduler option has been ported to `src/simulator`
* A `ThreeLogDistancePropagationLossModel` has been added to `src/devices/wifi`
* `ConstantAccelerationMobilityModel` in `src/mobility/constant-acceleration-mobility-model.h`
* A new emulation mode is supported with the `TapBridge` net device (see `src/devices/tap-bridge`)
* A new facility for naming ns-3 Objects is included (see `src/core/names.{cc,h}`)
* Wifi multicast support has been added in `src/devices/wifi`

### Changes to existing API

* Some fairly significant changes have been made to the API of the random variable code. Please see the ns-3 manual and `src/core/random-variable.cc` for details.
* The trace sources in the various NetDevice classes has been completely reworked to allow for a consistent set of trace sources across the devices. The names of the trace sources have been changed to provide some context with respect to the level at which the trace occurred. A new set of trace sources has been added which emulates the behavior of packet sniffers. These sources have been used to implement tcpdump- like functionality and are plumbed up into the helper classes. The user-visible changes are the trace source name changes and the ability to do promiscuous-mode pcap tracing via helpers. For further information regarding these changes, please see the ns-3 manual
* `StaticMobilityModel` has been renamed `ConstantPositionMobilityModel` `StaticSpeedMobilityModel` has been renamed `ConstantVelocityMobilityModel`
* The Callback templates have been extended to support more parameters. See `src/core/callback.h`
* Many helper API have been changed to allow passing Object-based parameters as string names to ease working with the object name service.
* The Config APIs now accept path segments that are names defined by the object name service.
* Minor changes were made to make the system build under the Intel C++ compiler.
* Trace hooks for association and deassociation to/from an access point were added to `src/devices/wifi/nqsta-wifi-mac.cc`

### Changed behavior

* The tracing system rework has introduced some significant changes in the behavior of some trace sources, specifically in the positioning of trace sources in the device code. For example, there were cases where the packet transmit trace source was hit before the packet was enqueued on the device transmit quueue. This now happens just before the packet is transmitted over the channel medium. The scope of the changes is too large to be included here. If you have concerns regarding trace semantics, please consult the net device documentation for details. As is usual, the ultimate source for documentation is the net device source code.

## Changes from ns-3.2 to ns-3.3

### New API

* ns-3 ABORT macros in `src/core/abort.h` `Config::MatchContainer` `ConstCast` and `DynamicCast` helper functions for `Ptr` casting `StarTopology` added to several topology helpers `NetDevice::IsBridge ()`
* 17-11-2008; changeset [4c1c3f6bcd03](http://code.nsnam.org/ns-3-dev/rev/4c1c3f6bcd03)
* The PppHeader previously defined in the point-to-point-net-device code has been made public.
* 17-11-2008; changeset [16c2970a0344](http://code.nsnam.org/ns-3-dev/rev/16c2970a0344)
* An emulated net device has been added as enabling technology for ns-3 emulation scenarios. See `src/devices/emu` and `examples/emu-udp-echo.cc` for details.
* 17-11-2008; changeset [4222173d1e6d](http://code.nsnam.org/ns-3-dev/rev/4222173d1e6d)
* Added method `InternetStackHelper::EnableAsciiChange` to allow allow a user to hook ascii trace to the drop trace events in `Ipv4L3Protocol` and `ArpL3Protocol`.

### Changes to existing API

* `NetDevice::MakeMulticastAddress()` was renamed to `NetDevice::GetMulticast()` and the original `GetMulticast()` removed
* Socket API changes:
  * return type of `SetDataSentCallback ()` changed from `bool` to `void`
  * `Socket::Listen()` no longer takes a queueLimit argument
* As part of the Wifi Phy rework, there have been several API changes at the low level and helper API level.
* At the helper API level, the `WifiHelper` was split to three classes: a `WifiHelper`, a `YansWifiChannel` helper, and a `YansWifiPhy` helper. Some functions like Ascii and Pcap tracing functions were moved from class `WifiHelper` to class `YansWifiPhyHelper`.
* At the low-level API, there have been a number of changes to make the Phy more modular:
* `composite-propagation-loss-model.h` is removed
* `DcfManager::NotifyCcaBusyStartNow()` has changed name
* fragmentation related functions (e.g. `DcaTxop::GetNFragments()`) have changed API to account for some implementation changes
* Interference helper and error rate model added
* `JakesPropagationLossModel::GetLoss()` moved to `PropagationLoss` class
* base class `WifiChannel` made abstract
* `WifiNetDevice::SetChannel()` removed
* a `WifiPhyState` helper class added
* addition of the `YansWifiChannel` and `YansWifiPhy` classes
* 17-11-2008; changeset [dacfd1f07538](http://code.nsnam.org/ns-3-dev/rev/dacfd1f07538)
* Change attribute `RxErrorModel` to `ReceiveErrorModel` in `CsmaNetDevice` for consistency between devices.

### Changed behavior

* 17-11-2008; changeset [ed0dfce40459](http://code.nsnam.org/ns-3-dev/rev/ed0dfce40459)
* Relax reasonableness testing in Ipv4AddressHelper::SetBase to allow the assignment of /32 addresses.
* 17-11-2008; changeset [756887a9bbea](http://code.nsnam.org/ns-3-dev/rev/756887a9bbea)
* Global routing supports bridge devices.

## Changes from ns-3.1 to ns-3.2

### New API

* 26-08-2008; changeset [5aa65b1ea001](http://code.nsnam.org/ns-3-dev/rev/5aa65b1ea001)
* Add multithreaded and real-time simulator implementation. Allows for emulated net devices running in threads other than the main simulation thread to schedule events. Allows for pacing the simulation clock at 1x real-time.
* 26-08-2008; changeset [c69779f5e51e](http://code.nsnam.org/ns-3-dev/rev/c69779f5e51e)
* Add threading and synchronization primitives. Enabling technology for multithreaded simulator implementation.

### New API in existing classes

* 01-08-2008; changeset [a18520551cdf](http://code.nsnam.org/ns-3-dev/rev/a18520551cdf)
* class `ArpCache` has two new attributes: `MaxRetries` and a `Drop` trace. It also has some new public methods but these are mostly for internal use.

### Changes to existing API

* 05-09-2008; changeset [aa1fb0f43571](http://code.nsnam.org/ns-3-dev/rev/aa1fb0f43571)
* Change naming of MTU and packet size attributes in CSMA and Point-to-Point devices
  After much discussion it was decided that the preferred way to think about the different senses of transmission units and encapsulations was to call the MAC MTU simply MTU and to use the overall packet size as the PHY-level attribute of interest. See the Doxygen of CsmaNetDevice::SetFrameSize and PointToPointNetDevice::SetFrameSize for a detailed description.
* 25-08-2008; changeset [e5ab96db540e](http://code.nsnam.org/ns-3-dev/rev/e5ab96db540e)
* bug 273: constify packet pointers.
  The normal and the promiscuous receive callbacks of the NetDevice API have been changed from:

  ```cpp
  Callback<bool,Ptr<NetDevice>,Ptr<Packet>,uint16_t,const Address &>
  Callback<bool,Ptr<NetDevice>, Ptr<Packet>, uint16_t,
           const Address &, const Address &, enum PacketType>
  ```

  to:

  ```cpp
  Callback<bool,Ptr<NetDevice>,Ptr<const Packet>,uint16_t,const Address &>
  Callback<bool,Ptr<NetDevice>, Ptr<const Packet>, uint16_t,
           const Address &, const Address &, enum PacketType>
  ```

  to avoid the kind of bugs reported in [bug 273](http://www.nsnam.org/bugzilla/show_bug.cgi?id=273). Users who implement a subclass of the `NetDevice` base class need to change the signature of their `SetReceiveCallback` and `SetPromiscReceiveCallback` methods.

* 04-08-2008; changeset [cba7b2b80fe8](http://code.nsnam.org/ns-3-dev/rev/cba7b2b80fe8)
* Cleanup of MTU confusion and initialization in `CsmaNetDevice`
  The MTU of the `CsmaNetDevice` defaulted to 65535. This did not correspond with the expected MTU found in Ethernet-like devices. Also there was not clear documentation regarding which MTU was being set. There are two MTU here, one at the MAC level and one at the PHY level. We split out the MTU setting to make this more clear and set the default PHY level MTU to 1500 to be more like Ethernet. The encapsulation mode defaults to LLC/SNAP which then puts the MAC level MTU at 1492 by default. We allow users to now set the encapsulation mode, MAC MTU and PHY MTU while keeping the three values consistent. See the Doxygen of `CsmaNetDevice::SetMaxPayloadLength` for a detailed description of the issues and solution.

* 21-07-2008; changeset [99698bc858e8](http://code.nsnam.org/ns-3-dev/rev/99698bc858e8)
* class NetDevice has added a pure virtual method that must be implemented by all subclasses:

  ```cpp
  virtual void SetPromiscReceiveCallback (PromiscReceiveCallback cb) = 0;
  ```

  All NetDevices must support this method, and must call this callback when processing packets in the receive direction (the appropriate place to call this is device-dependent). An approach to stub this out temporarily, if you do not care about immediately enabling this functionality, would be to add this to your device:

  ```cpp
  void
  ExampleNetDevice::SetPromiscReceiveCallback (NetDevice::PromiscReceiveCallback cb)
  {
    NS_ASSERT_MSG (false, "No implementation yet for SetPromiscReceiveCallback");
  }
  ```

  To implement this properly, consult the `CsmaNetDevice` for examples of when the `m_promiscRxCallback` is called.

* 03-07-2008; changeset [d5f8e5fae1c6](http://code.nsnam.org/ns-3-dev/rev/d5f8e5fae1c6)
* Miscellaneous cleanup of Udp Helper API, to fix bug 234

  ```cpp
  class UdpEchoServerHelper
  {
  public:
  - UdpEchoServerHelper ();
  - void SetPort (uint16_t port);
  + UdpEchoServerHelper (uint16_t port);
  +
  + void SetAttribute (std::string name, const AttributeValue &value);
  ApplicationContainer Install (NodeContainer c);
  ```

  ```cpp
  class UdpEchoClientHelper
  {
  public:
  - UdpEchoClientHelper ();
  + UdpEchoClientHelper (Ipv4Address ip, uint16_t port);
  - void SetRemote (Ipv4Address ip, uint16_t port);
  - void SetAppAttribute (std::string name, const AttributeValue &value);
  + void SetAttribute (std::string name, const AttributeValue &value);
  ApplicationContainer Install (NodeContainer c);
  ```

* 03-07-2008; changeset [3cdd9d60f7c7](http://code.nsnam.org/ns-3-dev/rev/3cdd9d60f7c7)
* Rename all instances method names using `Set..Parameter` to `Set..Attribute` (bug 232)
* How to fix your code: Any use of helper API that was using a method `Set...Parameter()` should be changed to read `Set...Attribute()`. e.g.,

  ```cpp
  - csma.SetChannelParameter ("DataRate", DataRateValue (5000000));
  - csma.SetChannelParameter ("Delay", TimeValue (MilliSeconds (2)));
  + csma.SetChannelAttribute ("DataRate", DataRateValue (5000000));
  + csma.SetChannelAttribute ("Delay", TimeValue (MilliSeconds (2)));
  ```

### Changed behavior

* 07-09-2008; changeset [5d836ab1523b](http://code.nsnam.org/ns-3-dev/rev/5d836ab1523b)
* Implement a finite receive buffer for TCP
  The native TCP model in TcpSocketImpl did not support a finite receive buffer. This changeset adds the following functionality in this regard:
* Being able to set the receiver buffer size through the attributes system.
* This receiver buffer size is now correctly exported in the TCP header as the advertised window. Prior to this changeset, the TCP header advertised window was set to the maximum size of 2^16 bytes. window
* The aforementioned window size is correctly used for flow control, i.e. the sending TCP will not send more data than available space in the receiver's buffer.
* In the case of a receiver window collapse, when a advertised zero-window packet is received, the sender enters the persist probing state in which it sends probe packets with one payload byte at exponentially backed-off intervals up to 60s. The receiver will continue to send advertised zero-window ACKs of the old data so long as the receiver buffer remains full. When the receiver window clears up due to an application read, the TCP will finally ACK the probe byte, and update its advertised window appropriately.
  See [bug 239](http://www.nsnam.org/bugzilla/show_bug.cgi?id=239) for more.
* 07-09-2008; changeset [7afa66c2b291](http://code.nsnam.org/ns-3-dev/rev/7afa66c2b291)
* Add correct FIN exchange behavior during TCP closedown
  The behavior of the native TcpSocketImpl TCP model was such that the final FIN exchange was not correct, i.e. calling Socket::Close didn't send a FIN packet, and even if it had, the ACK never came back, and even if it had, the ACK would have incorrect sequence number. All these various problems have been addressed by this changeset. See [bug 242](http://www.nsnam.org/bugzilla/show_bug.cgi?id=242) for more.
* 28-07-2008; changeset [6f68f1044df1](http://code.nsnam.org/ns-3-dev/rev/6f68f1044df1)
  * OLSR: HELLO messages hold time changed to `3*hello` interval from hello interval. This is an important bug fix as hold time == refresh time was never intentional, as it leads to instability in neighbor detection.
