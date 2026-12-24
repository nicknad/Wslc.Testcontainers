#include <gtest/gtest.h>

#include "internal/tcp_http.hpp"
#include "support/integration.hpp"
#include "wslc/modules/azure_service_bus.hpp"

#include <chrono>
#include <string>

using wslc::modules::AzureServiceBusBuilder;
using wslc::modules::AzureServiceBusContainer;

TEST(AzureServiceBusModule, RequiresExplicitLicenseAcceptance)
{
    AzureServiceBusBuilder builder;
    EXPECT_THROW(static_cast<void>(builder.Build()), wslc::WslException);
}

TEST(IntegrationModules, AzureServiceBusStartsAndRestartsWithItsSqlBackend)
{
    WSLC_SKIP_UNLESS_INTEGRATION();

    auto emulator = AzureServiceBusBuilder{}.WithLicenseAccepted().WithWaitTimeout(std::chrono::minutes(4)).Build();
    const auto assertEndpoints = [&emulator]
    {
        const auto messaging = emulator.GetConnectEndpoint(AzureServiceBusContainer::DefaultPort);
        const auto management = emulator.GetConnectEndpoint(AzureServiceBusContainer::ManagementPort);
        EXPECT_NE(messaging.Port, management.Port);
        EXPECT_TRUE(emulator.GetConnectionString().starts_with("Endpoint=sb://" + messaging.Host + ":" +
                                                               std::to_string(messaging.Port) + ";"));
        EXPECT_TRUE(emulator.GetManagementConnectionString().starts_with("Endpoint=sb://" + management.Host + ":" +
                                                                         std::to_string(management.Port) + ";"));
        EXPECT_TRUE(wslc::internal::HttpGetSucceeds(management.Host, management.Port, "/health", {}, true));
    };

    emulator.Start();
    assertEndpoints();
    emulator.Stop();
    EXPECT_FALSE(emulator.IsStarted());
    emulator.Start();
    assertEndpoints();
}
