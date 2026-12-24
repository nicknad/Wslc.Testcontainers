#include "wslc/modules/azure_service_bus.hpp"

#include "internal/tcp_http.hpp"
#include "internal/util.hpp"
#include "wslc/modules/sqlserver.hpp"

namespace wslc::modules
{

AzureServiceBusBuilder::AzureServiceBusBuilder()
    : WslModuleBuilder("mcr.microsoft.com/azure-messaging/servicebus-emulator:2.0.1",
                       AzureServiceBusContainer::DefaultPort, "")
{
}

AzureServiceBusBuilder& AzureServiceBusBuilder::WithLicenseAccepted()
{
    m_licenseAccepted = true;
    return *this;
}

AzureServiceBusContainer AzureServiceBusBuilder::Build()
{
    if (!m_licenseAccepted)
    {
        throw WslException(
            "Call WithLicenseAccepted() after reviewing the Azure Service Bus Emulator and SQL Server license terms.");
    }

    auto emulator = BuildContainer();
    // Use a per-instance 128-bit password with a prefix that meets SQL Server's complexity policy.
    auto password = "Aa1!" + internal::RandomHex(32);
    auto sql = SqlServerBuilder{}.WithPassword(password).WithWaitTimeout(WaitTimeout()).WithReuse(false).Build();
    emulator.OwnLoopbackDependency(
        std::move(sql.m_inner), SqlServerContainer::DefaultPort,
        [password](int port)
        {
            return std::map<std::string, std::string>{
                {"SQL_SERVER", std::string(WslContainer::c_hostLoopbackName) + "," + std::to_string(port)},
                {"MSSQL_SA_PASSWORD", password}};
        },
        password);
    return AzureServiceBusContainer(std::move(emulator));
}

WslContainerBuilder& AzureServiceBusBuilder::Configure(WslContainerBuilder& builder)
{
    return builder.WithCommand("/ServiceBus_Emulator/Microsoft.Cloud.ServiceBus.Emulator.Host")
        .WithEnvironment("ACCEPT_EULA", "Y")
        .WithPort(AzureServiceBusContainer::ManagementPort)
        .WithWaitStrategy(
            waiting::ForWsl()
                .WithTimeout(WaitTimeout())
                .Until("Azure Service Bus emulator health endpoint to return success",
                       [](waiting::IWaitTarget& target, std::stop_token token)
                       {
                           const auto endpoint = target.GetConnectEndpoint(AzureServiceBusContainer::ManagementPort);
                           return internal::HttpGetSucceeds(endpoint.Host, endpoint.Port, "/health", token, true);
                       }));
}

AzureServiceBusContainer::AzureServiceBusContainer(WslContainer inner) : WslModuleContainer(std::move(inner)) {}

std::string AzureServiceBusContainer::GetConnectionString() const
{
    return FormatConnectionString(DefaultPort);
}

std::string AzureServiceBusContainer::GetManagementConnectionString() const
{
    return FormatConnectionString(ManagementPort);
}

std::string AzureServiceBusContainer::FormatConnectionString(int port) const
{
    return "Endpoint=sb://" + FormatEndpoint(GetConnectEndpoint(port)) +
           ";SharedAccessKeyName=RootManageSharedAccessKey;SharedAccessKey=SAS_KEY_VALUE;UseDevelopmentEmulator=true;";
}

} // namespace wslc::modules
