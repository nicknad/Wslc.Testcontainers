#pragma once

#include "wslc/wsl_module_builder.hpp"
#include "wslc/wsl_module_container.hpp"

#include <string>

namespace wslc::modules
{

class AzureServiceBusContainer;

/// <summary>Builds Microsoft's Azure Service Bus emulator and its dedicated SQL Server backend.</summary>
class AzureServiceBusBuilder final : public WslModuleBuilder<AzureServiceBusBuilder>
{
public:
    /// <summary>Initializes the builder with the default Azure Service Bus emulator image.</summary>
    AzureServiceBusBuilder();

    /// <summary>Accepts the Microsoft Azure Service Bus Emulator and SQL Server license terms.</summary>
    AzureServiceBusBuilder& WithLicenseAccepted();

    /// <summary>Builds the emulator and its SQL Server backend without starting either container.</summary>
    /// <exception cref="WslException">The license terms were not accepted.</exception>
    AzureServiceBusContainer Build();

protected:
    WslContainerBuilder& Configure(WslContainerBuilder& builder) override;
    int ReadyMessageOccurrences() const override { return 0; }

private:
    bool m_licenseAccepted = false;
};

/// <summary>An Azure Service Bus emulator with an owned SQL Server backend.</summary>
class AzureServiceBusContainer final : public WslModuleContainer
{
public:
    /// <summary>The Linux TCP port for AMQP messaging (5672).</summary>
    static constexpr int DefaultPort = 5672;

    /// <summary>The Linux TCP port for management and health checks (5300).</summary>
    static constexpr int ManagementPort = 5300;

    /// <summary>Returns an emulator connection string for messaging clients.</summary>
    std::string GetConnectionString() const;

    /// <summary>Returns an emulator connection string for management clients.</summary>
    std::string GetManagementConnectionString() const;

private:
    friend class AzureServiceBusBuilder;
    explicit AzureServiceBusContainer(WslContainer inner);
    std::string FormatConnectionString(int port) const;
};

} // namespace wslc::modules
