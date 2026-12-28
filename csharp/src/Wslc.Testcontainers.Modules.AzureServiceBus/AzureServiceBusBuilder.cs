using System.Globalization;
using System.Security.Cryptography;
using Wslc.Testcontainers.Modules.SqlServer;
using Wslc.Testcontainers.Waiting;

namespace Wslc.Testcontainers.Modules.AzureServiceBus;

/// <summary>Builds Microsoft's Azure Service Bus emulator and its dedicated SQL Server backend.</summary>
public sealed class AzureServiceBusBuilder : WslModuleBuilder<AzureServiceBusBuilder>
{
    private bool _licenseAccepted;

    /// <summary>Initializes the builder with the default Azure Service Bus emulator image.</summary>
    public AzureServiceBusBuilder()
        : base("mcr.microsoft.com/azure-messaging/servicebus-emulator:2.0.1", AzureServiceBusContainer.DefaultPort, string.Empty)
    {
    }

    /// <summary>Accepts the Microsoft Azure Service Bus Emulator and SQL Server license terms.</summary>
    public AzureServiceBusBuilder WithLicenseAccepted()
    {
        _licenseAccepted = true;
        return this;
    }

    /// <summary>Builds the emulator and its SQL Server backend without starting either container.</summary>
    /// <exception cref="InvalidOperationException">The license terms were not accepted.</exception>
    public AzureServiceBusContainer Build()
    {
        if (!_licenseAccepted)
        {
            throw new InvalidOperationException("Call WithLicenseAccepted() after reviewing the Azure Service Bus Emulator and SQL Server license terms.");
        }

        var emulator = BuildCoreContainer();
        // Use a per-instance 128-bit password with a prefix that meets SQL Server's complexity policy.
        var password = $"Aa1!{Convert.ToHexString(RandomNumberGenerator.GetBytes(16))}";
        var sql = new SqlServerBuilder().WithPassword(password).WithWaitTimeout(WaitTimeout).WithReuse(false).Build();
        emulator.OwnLoopbackDependency(sql, SqlServerContainer.DefaultPort, port =>
            new Dictionary<string, string>(2, StringComparer.Ordinal)
            {
                ["SQL_SERVER"] = string.Create(CultureInfo.InvariantCulture, $"{WslContainer.HostLoopbackName},{port}"),
                ["MSSQL_SA_PASSWORD"] = password,
            }, password);
        return new(emulator);
    }

    /// <inheritdoc />
    protected override int ReadyMessageOccurrences => 0;

    /// <inheritdoc />
    protected override WslContainerBuilder Configure(WslContainerBuilder builder) =>
        builder
            .WithCommand("/ServiceBus_Emulator/Microsoft.Cloud.ServiceBus.Emulator.Host")
            .WithEnvironment("ACCEPT_EULA", "Y")
            .WithPort(AzureServiceBusContainer.ManagementPort)
            .WithWaitStrategy(new HttpWaitStrategy("/health", AzureServiceBusContainer.ManagementPort, RequireSuccessStatusCode: true)
            {
                Timeout = WaitTimeout,
            });
}
