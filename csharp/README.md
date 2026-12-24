# Wslc.Testcontainers

Ephemeral, isolated **WSL containers** for .NET integration tests — a Testcontainers-style API built
directly on the official [`Microsoft.WSL.Containers`](https://www.nuget.org/packages/Microsoft.WSL.Containers)
runtime. No Docker daemon required.

```csharp
using Wslc.Testcontainers.Modules.PostgreSql;

await using var postgres = new PostgreSqlBuilder()
    .WithPassword("secret")
    .Build();

await postgres.StartAsync();

var connectionString = postgres.GetConnectionString();
```

> Using the core `WslContainerBuilder` instead? WSLC never runs the image's ENTRYPOINT/CMD
> automatically, so a container needs an explicit init process: `Build()` throws unless you call
> `WithCommand(...)` to run the image's service, or `WithKeepAliveShell()` for a container you
> drive only through `ExecAsync`/`StartProcess`. Use a module builder for common services.

> **Security: defaults are for *trusted* test dependencies, not hostile code.**
> Out of the box this library (and the underlying WSL container runtime) provides
> **no security boundary**: containers run bridged with full egress, processes run as
> the image default user (usually root) with no seccomp or user-namespace controls,
> and every `WithVolume` is a write path onto the Windows host. The library exposes no
> capability controls. Do **not** run untrusted or agent-generated code with default
> settings. If you need containment (e.g. an agent that may only talk to the API that
> invoked it), see [Agent containment](docs/usage.md#agent-containment-note).
> `WithNetworkingMode(Isolated)` is the boundary that works, while `WithScratchVolume`
> avoids exposing a Windows directory rather than avoiding Windows storage entirely.
>
> **Egress allowlisting is intentionally not provided.** Containers start without
> `CAP_NET_ADMIN` (the runtime seeds a Docker-like default capability set). The SDK
> (`Microsoft.WSL.Containers` 3.0.5 and later) can request capability additions and
> drops, but computer policy can block additions (`WSLC_E_CAPABILITY_ADDITIONS_DISABLED`)
> and this library does not expose them. The SDK exposes no outbound network policy API
> either. The only enforcement this library offers is removing the NIC entirely
> (`WithNetworkingMode(Isolated)`). A library cannot fix this from inside the container;
> it needs runtime-side egress policy support.

## Requirements

- Windows 10 2004+ or Windows 11 (x64 / AMD64). ARM64 is not supported or tested.
- WSL **2.9.3 or newer** with container support: `wsl --install` (or `wsl --update`)
- .NET 8, 10 or 11 on Windows
- Built on `Microsoft.WSL.Containers` 3.1.0. The general runtime floor is WSL 2.9.3;
  the Azure Service Bus emulator module requires WSL 3.0.5 or newer.

## Install

```powershell
dotnet add package Wslc.Testcontainers
dotnet add package Wslc.Testcontainers.Modules.PostgreSql
dotnet add package Wslc.Testcontainers.Modules.Redis
dotnet add package Wslc.Testcontainers.Modules.Valkey
dotnet add package Wslc.Testcontainers.Modules.MariaDb
dotnet add package Wslc.Testcontainers.Modules.SqlServer
dotnet add package Wslc.Testcontainers.Modules.RabbitMq
dotnet add package Wslc.Testcontainers.Modules.MongoDb
dotnet add package Wslc.Testcontainers.Modules.Nats
dotnet add package Wslc.Testcontainers.Modules.MailPit
dotnet add package Wslc.Testcontainers.Modules.RustFs
dotnet add package Wslc.Testcontainers.Modules.WireMock
dotnet add package Wslc.Testcontainers.Modules.Qdrant
dotnet add package Wslc.Testcontainers.Modules.ClickHouse
dotnet add package Wslc.Testcontainers.Modules.Vault
dotnet add package Wslc.Testcontainers.Modules.Keycloak
dotnet add package Wslc.Testcontainers.Modules.Elasticsearch
dotnet add package Wslc.Testcontainers.Modules.Kafka
dotnet add package Wslc.Testcontainers.Modules.Azurite
dotnet add package Wslc.Testcontainers.Modules.AzureServiceBus
dotnet add package Wslc.Testcontainers.Modules.Mosquitto
dotnet add package Wslc.Testcontainers.Modules.HiveMq
dotnet add package Wslc.Testcontainers.Modules.Artemis
```

Versions come from `Directory.Build.props` (`VersionPrefix`, see `CHANGELOG.md`).
For local development the `examples/` use `ProjectReference`; consumers use
the `PackageReference` lines above. To pack locally:

```powershell
dotnet pack src/Wslc.Testcontainers -c Release
```

## Core concepts

| Concept               | Description                                                                                   |
| --------------------- | --------------------------------------------------------------------------------------------- |
| `WslContainerBuilder` | Mutable, `With...`/`From...` builder. Every call mutates and returns the same builder; `Build()` snapshots. |
| `WslContainer`        | One disposable container in its own WSL session. Create with `Build()`, start with `StartAsync()`. |
| `Wait`                | Readiness strategies (`IWaitStrategy`) evaluated by `StartAsync()` before it completes.       |
| `IWslProcess`         | A long-running process started with `StartProcess` (must be disposed).                        |

Each `WslContainer` owns a dedicated WSL session with its own storage, so tests are isolated and can
run in parallel. Instances are named `wslc-{session}-{random}` and are destroyed by `DisposeAsync()`.

## Sources

```csharp
.WithImage("docker.io/library/redis:7")          // pull (cached in session storage)
.FromTarball(@"C:\images\rootfs.tar", "app:test") // import a root filesystem tarball
```

If `WSLC_DEFAULT_IMAGE` is set, it is used when no source is configured.

## Builder

| Method                                                            | Purpose                                                            |
| ----------------------------------------------------------------- | ------------------------------------------------------------------ |
| `WithImage(image)`                                                | Use a container image. Pulled on first use.                        |
| `FromTarball(path, imageName?)`                                   | Import a root filesystem tarball as an image.                      |
| `WithCommand(command, params args)`                               | Init process. Required (with `WithKeepAliveShell`) — the image ENTRYPOINT/CMD never runs automatically. |
| `WithKeepAliveShell()`                                            | Runs a keep-alive shell as the init process for a container driven only through `ExecAsync`/`StartProcess`. |
| `WithWorkingDirectory(path)`                                      | Working directory for the init process and execs.                  |
| `WithEnvironment(name, value)` / `WithEnvironmentVariables(dict)` | Variables scoped to container processes.                           |
| `WithPort(containerPort)` / `WithPort(port, bindAddress)` / `WithPort(port, IPAddress)` | Exposes a Linux TCP port on a dynamic Windows port; the optional per-port Windows bind address defaults to loopback (pass `0.0.0.0` or `IPAddress.Any` to expose on the LAN). UDP is not supported — the WSLC runtime returns `E_NOTIMPL` for UDP mappings. |
| `WithPort(port, hostPort)` / `WithPort(port, hostPort, bindAddress)` | Exposes a Linux TCP port on a specific Windows host port instead of a dynamic one. Use it for services that must advertise the address clients reach them on (e.g. Kafka's advertised listener); `StartAsync` fails if the host port is already in use. |
| `WithNetworkingMode(mode)`                                      | `Bridged` (default) or `Isolated` (no NIC — no ports or waits allowed; the only containment mode).                     |
| `WithCpuCount(n)` / `WithMemoryMegabytes(n)`                    | Caps for the session VM.                                                                    |
| `WithScratchVolume(name, containerPath, sizeBytes, ...)`          | Scratch VHD volume (ext4, recreated empty every start) instead of a bind mount.             |
| `WithWaitStrategy(strategy)`                                      | Adds a readiness condition. All must pass.                         |
| `WithFile(hostPath, containerPath)`                               | Copies a Windows file (≤1 GiB) into the container. Absolute Linux dest. |
| `WithVolume(hostPath, containerPath)` / `WithVolume(..., VolumeAccess)` | Mounts a Windows directory. Order is host, container. |
| `WithReuse(true)`                                                 | Keeps session storage (and cached images) between runs (see Reuse). |
| `WithReadinessTimeout(timeout)`                                   | Readiness budget that bounds the whole startup (must be ≥ sum of wait timeouts). Default 120 s. |
| `WithStopTimeout(timeout)`                                        | Grace period after SIGTERM before the runtime kills the init process (1 s–24 h). Default 10 s. |

## Working with the container

```csharp
using Wslc.Testcontainers;

// Execute and capture output
ExecResult result = await container.ExecAsync("ps", ["aux"]);
Console.WriteLine(result.ExitCode);

// Shell script through /bin/sh -c (pipelines, redirection, globbing, builtins)
ExecResult shell = await container.ExecShellAsync("ps aux | grep app | wc -l");

// Options: environment, working directory, stdin, timeout (pass null for defaults)
var result2 = await container.ExecAsync("psql", ["-c", "SELECT 1"], new ExecOptions
{
    Environment = new Dictionary<string, string> { ["PGPASSWORD"] = "secret" },
    Timeout = TimeSpan.FromSeconds(30),
}, CancellationToken.None);

// Long-running processes (ProcessOptions: working directory + environment only;
// an ExecOptions carrying StandardInput/Timeout is rejected with ArgumentException)
IWslProcess process = container.StartProcess("sleep", ["3600"]);
Console.WriteLine(process.Id);
await process.KillAsync();
await process.DisposeAsync();

// Output from the init process, ExecAsync and StartProcess all flows
// through container.SubscribeLogs() (infinite until cancelled — bound with CTS or LogDumper;
// container.GetRecentLogs() returns a bounded tail snapshot without blocking).

// Files (≤1 GiB each way; container paths must be absolute Linux paths)
await container.CopyToAsync(@".\fixtures\app.conf", "/etc/app/app.conf");
await container.CopyFromAsync("/var/log/app.log", @".\artifacts\app.log");

// Bounded tail snapshot (never blocks; returns the newest lines)
var recent = container.GetRecentLogs(50);

// Logs (infinite stream — always cancel; see docs/troubleshooting.md)
using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(3));
await foreach (var line in container.SubscribeLogs(cts.Token))
{
    Console.WriteLine(line);
}
```

## Readiness

`StartAsync()` returns only after every configured strategy passes (or throws `WslReadinessException`).
On failure, call `ex.Describe()` and inspect `GetRecentLogs()` (bounded tail snapshot) — see [troubleshooting](docs/troubleshooting.md).

```csharp
using Wslc.Testcontainers.Waiting;

.WithWaitStrategy(Wait.ForWsl().UntilTcpPortIsOpen(5432))
.WithWaitStrategy(Wait.ForWsl().UntilHttpRequestSucceeds("/health", 8080))
.WithWaitStrategy(Wait.ForWsl().UntilProcessIsRunning("postgres"))
.WithWaitStrategy(Wait.ForWsl().UntilProcessExits("migration"))
.WithWaitStrategy(Wait.ForWsl().UntilMessageIsLogged("database system is ready"))
.WithWaitStrategy(Wait.ForWsl().UntilFileExists("/tmp/ready"))
```

Strategies support `WithTimeout(...)`, `WithRetryInterval(...)` and can be combined (the
composite keeps the left operand's timeout; nested composites are flattened):

```csharp
var strategy = Wait.ForWsl()
    .WithTimeout(TimeSpan.FromSeconds(60))
    .UntilTcpPortIsOpen(5432)
    .And(Wait.ForWsl().UntilMessageIsLogged("ready to accept connections"));
```

Mapped ports are dynamic by default (`WindowsPort = 0`): the WSL runtime assigns a free host port and
WSLC resolves it after start, so `GetConnectEndpoint(5432)` never collides between parallel tests.
Pass a host port (`WithPort(port, hostPort)`) to reserve a fixed one instead — needed by services
that must advertise the host address clients reach them on (e.g. Kafka); the runtime then fails
fast at start if the port is taken. Mappings are TCP-only: the WSLC runtime returns `E_NOTIMPL` for
UDP mappings. The Windows side binds loopback by default; pass a bind address (e.g. `"0.0.0.0"` or
`IPAddress.Any`) to override. TCP/HTTP readiness probes honor the configured bind address;
`GetConnectEndpoint(port)` returns the effective endpoint (wildcard bindings resolve to loopback:
`127.0.0.1` for `0.0.0.0`, `::1` for `::`).

## Lifecycle and cleanup

```csharp
using Wslc.Testcontainers;

await using var container = new WslContainerBuilder()
    .WithImage("docker.io/library/alpine:latest")
    .Build();

await container.StartAsync();
// tests...
// DisposeAsync stops processes, terminates the session and removes storage.
```

- `StopAsync()` stops processes and terminates the session but keeps storage (restart resets storage so `StartAsync` works again).
- `DisposeAsync()` also deletes ephemeral storage (reuse storage is preserved by design).
- Lifecycle calls are serialized; commands, copies and processes issued concurrently with
  `DisposeAsync` can fail with an exception instead of corrupting state.
- A process-exit hook performs best-effort cleanup if the test host crashes.
- At startup, `WslResourceReaper.CleanupAsync()` deletes ephemeral storage left behind by dead
  owners (PID-recycling safe, 7-day grace for corrupt metadata); `WithReuse(true)` storage is never reaped automatically — use `CleanupIncludingReuseAsync()` or `PurgeReuseAsync()`. WSLC only ever touches
  resources it created.

### Reuse

`WithReuse(true)` makes the instance name a hash of the builder configuration and keeps the session
storage between runs: the session VHD (and its pulled image cache) is reused, so the second run
skips the pull. Scratch volumes are still recreated empty on every start. Reuse is disabled under
CI unless `WSLC_REUSE_IN_CI=1`. See [reuse](docs/reuse.md) for when reuse is safe and how modules
encapsulate presets.

## Modules

Typed builders live in versioned module packages so tests stay declarative:

```csharp
using Wslc.Testcontainers.Modules.PostgreSql;
using Wslc.Testcontainers.Modules.Redis;
using Wslc.Testcontainers.Modules.Valkey;
using Wslc.Testcontainers.Modules.MariaDb;
using Wslc.Testcontainers.Modules.SqlServer;
using Wslc.Testcontainers.Modules.RabbitMq;
using Wslc.Testcontainers.Modules.MongoDb;
using Wslc.Testcontainers.Modules.Nats;
using Wslc.Testcontainers.Modules.MailPit;
using Wslc.Testcontainers.Modules.RustFs;
using Wslc.Testcontainers.Modules.WireMock;
using Wslc.Testcontainers.Modules.Qdrant;
using Wslc.Testcontainers.Modules.ClickHouse;
using Wslc.Testcontainers.Modules.Vault;
using Wslc.Testcontainers.Modules.Keycloak;
using Wslc.Testcontainers.Modules.Elasticsearch;
using Wslc.Testcontainers.Modules.Kafka;
using Wslc.Testcontainers.Modules.Azurite;
using Wslc.Testcontainers.Modules.Mosquitto;
using Wslc.Testcontainers.Modules.HiveMq;
using Wslc.Testcontainers.Modules.Artemis;

await using var postgres = new PostgreSqlBuilder().WithPassword("secret").Build();
await postgres.StartAsync();
var npgsql = postgres.GetConnectionString();

await using var redis = new RedisBuilder().Build();
await redis.StartAsync();
var endpoint = redis.GetEndpoint(); // host:port for StackExchange.Redis

await using var valkey = new ValkeyBuilder().Build();
await valkey.StartAsync();
var valkeyEndpoint = valkey.GetEndpoint(); // host:port, same protocol as Redis

await using var mariadb = new MariaDbBuilder().WithPassword("secret").Build();
await mariadb.StartAsync();
var mySql = mariadb.GetConnectionString(); // MySqlConnector format

await using var sqlServer = new SqlServerBuilder().WithPassword("yourStrong(!)Password").Build();
await sqlServer.StartAsync();
var msSql = sqlServer.GetConnectionString(); // Microsoft.Data.SqlClient format, database master

await using var rabbitmq = new RabbitMqBuilder().Build();
await rabbitmq.StartAsync();
var amqp = rabbitmq.GetConnectionString(); // amqp://user:pass@host:port/

await using var mongodb = new MongoDbBuilder().Build();
await mongodb.StartAsync();
var mongo = mongodb.GetConnectionString(); // mongodb://host:port

await using var nats = new NatsBuilder().WithJetStream().Build();
await nats.StartAsync();
var natsUrl = nats.GetConnectionString(); // nats://host:port

await using var mailpit = new MailPitBuilder().Build();
await mailpit.StartAsync();
var smtp = mailpit.GetSmtpEndpoint();  // host:port
var mailUi = mailpit.GetHttpEndpoint(); // http://host:port

await using var rustfs = new RustFsBuilder().Build();
await rustfs.StartAsync();
var s3 = rustfs.GetEndpoint(); // http://host:port + AccessKey/SecretKey

await using var wiremock = new WireMockBuilder().Build();
await wiremock.StartAsync();
var stubs = wiremock.GetEndpoint(); // http://host:port
await using var qdrant = new QdrantBuilder().Build();
await qdrant.StartAsync();
var qdrantHttp = qdrant.GetEndpoint(); // http://host:port; gRPC via GetConnectEndpoint(QdrantContainer.GrpcPort)
await using var clickhouse = new ClickHouseBuilder().Build();
await clickhouse.StartAsync();
var clickHouseClient = clickhouse.GetConnectionString(); // Host=...;Port=...;Username=...;Password=...;Database=...
await using var vault = new VaultBuilder().Build();
await vault.StartAsync();
var vaultAddress = vault.GetAddress(); // http://host:port; RootToken defaults to "root"
await using var keycloak = new KeycloakBuilder().Build();
await keycloak.StartAsync();
var issuer = keycloak.GetEndpoint(); // http://host:port; credentials via AdminUsername/AdminPassword
await using var elasticsearch = new ElasticsearchBuilder().Build();
await elasticsearch.StartAsync();
var rest = elasticsearch.GetEndpoint(); // http://host:port

await using var kafka = new KafkaBuilder().Build();
await kafka.StartAsync();
var bootstrapServers = kafka.GetBootstrapServers(); // 127.0.0.1:<fixed host port>

await using var azurite = new AzuriteBuilder().Build();
await azurite.StartAsync();
var storage = azurite.GetConnectionString(); // explicit Blob/Queue/Table endpoints
var blob = azurite.GetBlobEndpoint();         // http://host:port/devstoreaccount1

await using var serviceBus = new AzureServiceBusBuilder().WithLicenseAccepted().Build();
await serviceBus.StartAsync();
var messaging = serviceBus.GetConnectionString();            // ServiceBusClient
var management = serviceBus.GetManagementConnectionString(); // ServiceBusAdministrationClient

await using var mosquitto = new MosquittoBuilder().Build();
await mosquitto.StartAsync();
var mqtt = mosquitto.GetConnectionString(); // mqtt://host:port; the shipped config allows anonymous clients

await using var hivemq = new HiveMqBuilder().Build();
await hivemq.StartAsync();
var hivemqMqtt = hivemq.GetConnectionString(); // mqtt://host:port; the preset sets HIVEMQ_ALLOW_ALL_CLIENTS

await using var artemis = new ArtemisBuilder().WithCredentials("mqtt-user", "mqtt-pass").Build();
await artemis.StartAsync();
var artemisMqtt = artemis.GetConnectionString(); // mqtt://user:pass@host:port; anonymous without WithCredentials
```

> **Kafka reserves a fixed host port.** A broker tells clients to reconnect to its advertised
> listener, so the host port must be known before the container starts and cannot be dynamic. The
> module picks a free loopback port when you call `Build()`, and `StartAsync` fails fast if that port
> is taken by the time the container starts — so avoid starting several Kafka containers in parallel.
> All other modules keep dynamic ports.

The Azure Service Bus emulator owns a dedicated SQL Server container. Review the license terms
and host loopback behavior in the [usage guide](../docs/usage.md#azure-service-bus-emulator)
before opting in.

See `examples/Postgres/` (console) and `examples/Postgres.Tests/` (shared xUnit
fixture with per-test reset).

## Configuration

| Environment variable  | Meaning                                                     |
| --------------------- | ----------------------------------------------------------- |
| `WSLC_TIMEOUT`        | Default wait timeout (seconds or `TimeSpan`). Default 60 s. |
| `WSLC_DATA_DIRECTORY` | Root for instance storage. Default `%LOCALAPPDATA%\Wslc`.   |
| `WSLC_DEFAULT_IMAGE`  | Image used when none is configured.                         |
| `WSLC_REUSE`          | `1`/`true` enables reuse by default.                        |
| `WSLC_CLEANUP`        | `0`/`false` disables automatic storage cleanup.             |
| `WSLC_REUSE_IN_CI`    | `1`/`true` allows reuse under CI.                           |
| `WSLC_SESSION_ID`     | Overrides the session identifier used in instance names.    |

Inside every container these variables are also available: `WSLC_SESSION_ID`, `WSLC_INSTANCE_ID`,
`WSLC_CREATED_AT`, `WSLC_OWNER_PID`.

## Limitations

- `CopyToAsync`/`CopyFromAsync` and `WithFile` support **single files**; use `WithVolume` for directories.
- Sources are container images; WSLC does not manage regular WSL distributions.
- Port mappings require bridged networking, which WSLC enables automatically.

## Development

Building and testing require the .NET 10 SDK (`global.json`), which also opts into the
Microsoft Testing Platform; test-app options are passed after `--`.

```powershell
dotnet build Wslc.Testcontainers.slnx
dotnet test --solution Wslc.Testcontainers.slnx

# Real-runtime tests (pull public images, require WSL container support)
$env:WSLC_RUN_INTEGRATION = "1"
dotnet test --solution Wslc.Testcontainers.slnx

# Subset of the unit suite
dotnet test --project tests/Wslc.Testcontainers.Tests -f net10.0-windows10.0.19041.0 `
  -- --filter "FullyQualifiedName~WslPlatform"
```

## License

[MIT](LICENSE)
