namespace Wslc.Testcontainers.Modules.AzureServiceBus;

/// <summary>An Azure Service Bus emulator with an owned SQL Server backend.</summary>
public sealed class AzureServiceBusContainer : WslModuleContainer
{
    /// <summary>The Linux TCP port for AMQP messaging (5672).</summary>
    public const int DefaultPort = 5672;

    /// <summary>The Linux TCP port for management and health checks (5300).</summary>
    public const int ManagementPort = 5300;

    internal AzureServiceBusContainer(IWslContainer inner) : base(inner)
    {
    }

    /// <summary>Returns an emulator connection string for <c>ServiceBusClient</c>.</summary>
    public string GetConnectionString() => FormatConnectionString(DefaultPort);

    /// <summary>Returns an emulator connection string for <c>ServiceBusAdministrationClient</c>.</summary>
    public string GetManagementConnectionString() => FormatConnectionString(ManagementPort);

    private string FormatConnectionString(int port) =>
        $"Endpoint=sb://{FormatEndpoint(GetConnectEndpoint(port))};SharedAccessKeyName=RootManageSharedAccessKey;"
        + "SharedAccessKey=SAS_KEY_VALUE;UseDevelopmentEmulator=true;";
}
