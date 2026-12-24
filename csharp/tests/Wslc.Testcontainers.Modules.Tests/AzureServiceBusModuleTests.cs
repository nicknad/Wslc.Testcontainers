using Azure.Messaging.ServiceBus;
using Azure.Messaging.ServiceBus.Administration;
using Wslc.Testcontainers.Modules.AzureServiceBus;
using Wslc.Testcontainers.Testing;
using Xunit;

namespace Wslc.Testcontainers.Modules.Tests;

[CollectionDefinition("Azure Service Bus", DisableParallelization = true)]
public sealed class AzureServiceBusCollection;

[Collection("Azure Service Bus")]
public sealed class AzureServiceBusModuleTests
{
    [Fact]
    public void Requires_explicit_license_acceptance()
    {
        var builder = new AzureServiceBusBuilder();
        Assert.Throws<InvalidOperationException>(() => builder.Build());
    }

    [IntegrationFact]
    public async Task Sends_and_receives_after_start_and_restart()
    {
        await using var emulator = new AzureServiceBusBuilder()
            .WithLicenseAccepted()
            .WithWaitTimeout(TimeSpan.FromMinutes(4))
            .Build();
        var cancellationToken = TestContext.Current.CancellationToken;

        await emulator.StartAsync(cancellationToken);
        var logs = emulator.GetRecentLogs(100);
        Assert.Contains(true, logs.Select(line => line.Text.Contains("Password=[redacted];", StringComparison.Ordinal)));
        Assert.DoesNotContain(true, logs.Select(line => line.Text.Contains("Password=Aa1!", StringComparison.Ordinal)));
        await RoundTripAsync(emulator, cancellationToken);
        await emulator.StopAsync(cancellationToken);
        Assert.False(emulator.IsStarted);

        await emulator.StartAsync(cancellationToken);
        await RoundTripAsync(emulator, cancellationToken);
    }

    private static async Task RoundTripAsync(AzureServiceBusContainer emulator, CancellationToken cancellationToken)
    {
        var management = new ServiceBusAdministrationClient(emulator.GetManagementConnectionString());
        var queue = $"round-trip-{Guid.NewGuid():N}";
        await management.CreateQueueAsync(queue, cancellationToken);

        await using var client = new ServiceBusClient(emulator.GetConnectionString());
        await using var sender = client.CreateSender(queue);
        await using var receiver = client.CreateReceiver(queue);
        await sender.SendMessageAsync(new ServiceBusMessage("hello"), cancellationToken);
        var received = await receiver.ReceiveMessageAsync(TimeSpan.FromSeconds(15), cancellationToken);
        Assert.NotNull(received);
        Assert.Equal("hello", received.Body.ToString());
        await receiver.CompleteMessageAsync(received, cancellationToken);
    }
}
