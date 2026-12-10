# LibreHardwareMonitor dependency notice

Project: https://github.com/LibreHardwareMonitor/LibreHardwareMonitor
NuGet package: LibreHardwareMonitorLib
Pinned package version: 0.9.6
License: Mozilla Public License 2.0 (MPL-2.0)
Upstream license text: https://github.com/LibreHardwareMonitor/LibreHardwareMonitor/blob/master/LICENSE
Upstream source: https://github.com/LibreHardwareMonitor/LibreHardwareMonitor/tree/master/LibreHardwareMonitorLib
NuGet package metadata: https://www.nuget.org/packages/LibreHardwareMonitorLib/0.9.6

The package is consumed as an unmodified NuGet dependency by
tools/hardware_sensor_worker/HardwareSensorWorker.csproj. Its upstream
repository identifies separately licensed third-party components. Before
creating a redistributable installer, generate and review a complete dependency
license inventory for the resolved NuGet graph, and include every applicable
license and notice. Do not assume the top-level MPL-2.0 notice covers all
transitive components.

CMake copies this notice into the self-contained worker publish directory as
THIRD_PARTY_NOTICES.md. This notice does not replace the upstream license text
or any separately licensed transitive dependency notices. Before a public
installer is released, generate and review the exact resolved dependency
inventory and include the applicable license texts and source-offer information.
