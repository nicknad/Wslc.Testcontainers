# Usage — containers for testing

This guide shows how to use `Wslc.Testcontainers` for .NET integration tests.
It covers the core container, the PostgreSql/Redis/Valkey/MariaDB/SQL Server/RabbitMQ/Mosquitto/HiveMQ/Artemis/MongoDB/NATS/Mailpit/RustFS/WireMock/Qdrant/ClickHouse/Vault/Keycloak/Elasticsearch/Kafka/Azurite/Azure Service Bus modules, and the xUnit patterns
used in `examples/`. For failure triage see `troubleshooting.md`; for caching
semantics see `reuse.md`.

> Scope: hermetic **test dependencies** (databases, HTTP stubs, CLI tools).
> Running **untrusted agent code** inside a container is a different threat model —
> see [Agent containment](#agent-containment-note) at the end.

## Security model (read this first)

The defaults in this guide are for **trusted testcontainers only**. Neither this
library nor the underlying WSL container runtime offers an out-of-the-box security
boundary against hostile code running inside a container:

- **Full egress by default.** Bridged containers can reach the internet, the LAN and
  the Windows host. The SDK exposes no outbound filter. Containers start without
  `CAP_NET_ADMIN`, and this library exposes no capability controls, so the only enforced
  choice this library offers is the NIC-less `WithNetworkingMode(Isolated)`.
- **Root by default, no syscall filtering.** Processes run as the image default user
  (usually root). WSLC exposes no seccomp profiles, user namespaces or read-only rootfs.
  `Microsoft.WSL.Containers` 3.0.5 and later exposes capability additions and drops on
  container settings. Computer policy can block additions
  (`WSLC_E_CAPABILITY_ADDITIONS_DISABLED`), and this library does not expose them.
- **Mounts are host write paths.** Every writable `WithVolume` lets the container
  create/modify/delete files on the Windows host. The container cannot see host files
  it was not explicitly given — but anything mounted writable is fully exposed.
- **No image trust.** Images are pulled without signature verification; pin digests
  and prefer minimal images for anything sensitive.
- **Enterprise policy can block pulls.** Intune can disable WSL containers and restrict
  pulls to an approved registry allow list. Module presets pull from Docker Hub
  (`docker.io`) and Microsoft Container Registry (`mcr.microsoft.com`); on managed
  devices, mirror those images to an approved registry (override with `WithImage` or
  `WSLC_DEFAULT_IMAGE`) or the pull fails before startup.
- **Container activity is visible to MDE.** Defender for Endpoint reports process, file
  and network activity from WSL containers and correlates it with the Windows host.
  Treat test containers as auditable host activity, not a private sandbox.
- **Shared-host resources.** Without `WithCpuCount`/`WithMemoryMegabytes` a container can
  consume unbounded CPU/memory.

Per-container WSL sessions do isolate test dependencies from *each other* (own VM,
own storage VHD, own network namespace), which is what makes parallel trusted tests
safe. That is **test isolation, not a hostile-code sandbox**. To contain untrusted or
agent-generated code so it can only interact with the API that invoked it, you must
opt into the hardening primitives (`WithNetworkingMode(Isolated)`, `WithScratchVolume`,
loopback bind addresses, resource caps, short-lived tokens) —
see [Agent containment](#agent-containment-note). Egress filtering is not offered:
see [Egress policy](#egress-policy-not-offered).

## Requirements

- Windows 10 build 19041+ (x64/AMD64 only; ARM64 is not supported or tested), WSL **2.9.3+**
  with container support.
  Verify with `wsl --status` / `wsl --version`; in code `StartAsync()` fails fast
  with `WslRuntimeException` when components are missing.
- .NET 8, 10 or 11 on Windows. Building the repo needs the .NET 11 SDK
  (`global.json`); test options are passed after `--` (Microsoft Testing Platform).
- Built on `Microsoft.WSL.Containers` 3.1.0. The general runtime floor is WSL 2.9.3;
  the Azure Service Bus emulator module requires WSL 3.0.5 or newer.

```powershell
dotnet build Wslc.Testcontainers.slnx
dotnet test --solution Wslc.Testcontainers.slnx

# Real-runtime tests (pull public images, require WSL container support)
$env:WSLC_RUN_INTEGRATION = "1"
dotnet test --solution Wslc.Testcontainers.slnx
```

Install the packages you need:

```powershell
dotnet add package Wslc.Testcontainers
dotnet add package Wslc.Testcontainers.Modules.PostgreSql
dotnet add package Wslc.Testcontainers.Modules.Redis
dotnet add package Wslc.Testcontainers.Modules.Valkey
dotnet add package Wslc.Testcontainers.Modules.MariaDb
dotnet add package Wslc.Testcontainers.Modules.SqlServer
dotnet add package Wslc.Testcontainers.Modules.RabbitMq
dotnet add package Wslc.Testcontainers.Modules.Mosquitto
dotnet add package Wslc.Testcontainers.Modules.HiveMq
dotnet add package Wslc.Testcontainers.Modules.Artemis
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
```

## Quickstart

Minimal round-trip (`examples/Quickstart/Program.cs`):

```csharp
using Wslc.Testcontainers;

await using var container = new WslContainerBuilder()
    .WithImage("docker.io/library/alpine:latest")
    .WithCommand("/bin/sh", "-c", "while true; do sleep 3600; done")
    .WithEnvironment("HELLO", "wslc")
    .WithReadinessTimeout(TimeSpan.FromMinutes(2))
    .Build();

await container.StartAsync();

var whoami = await container.ExecAsync(
    "sh", ["-c", "echo $HELLO && uname -a"], cancellationToken: CancellationToken.None);
whoami.EnsureSuccess();
Console.WriteLine($"exit={whoami.ExitCode} stdout={whoami.Stdout.Trim()}");
```

Postgres with the typed module (declarative, no manual waits):

```csharp
using Wslc.Testcontainers.Modules.PostgreSql;

await using var postgres = new PostgreSqlBuilder().WithPassword("secret").Build();
await postgres.StartAsync();
var connectionString = postgres.GetConnectionString(); // Host=127.0.0.1;Port=<dynamic>;...
```

Redis:

```csharp
using Wslc.Testcontainers.Modules.Redis;

await using var redis = new RedisBuilder().Build();
await redis.StartAsync();
var endpoint = redis.GetEndpoint(); // host:port for StackExchange.Redis
```

Valkey (Redis-compatible protocol):

```csharp
using Wslc.Testcontainers.Modules.Valkey;

await using var valkey = new ValkeyBuilder().Build();
await valkey.StartAsync();
var endpoint = valkey.GetEndpoint(); // host:port, same protocol as Redis
```

MariaDB (MySqlConnector connection string):

```csharp
using Wslc.Testcontainers.Modules.MariaDb;

await using var mariadb = new MariaDbBuilder().WithPassword("secret").Build();
await mariadb.StartAsync();
var mySql = mariadb.GetConnectionString(); // Server=127.0.0.1;Port=<dynamic>;...
```

SQL Server Developer (Microsoft.Data.SqlClient connection string):

```csharp
using Wslc.Testcontainers.Modules.SqlServer;

await using var sqlServer = new SqlServerBuilder().WithPassword("yourStrong(!)Password").Build();
await sqlServer.StartAsync();
var msSql = sqlServer.GetConnectionString(); // Server=127.0.0.1,<dynamic>;Database=master;User Id=sa;...
```

The image does not create databases; `GetConnectionString()` targets `master`. Create additional
databases with `ExecAsync` (for example via `sqlcmd`) or point the connection string at an existing
database. The SA password must satisfy the SQL Server complexity policy. The module requests a
4 GB session because `sqlservr` requires at least 2000 MB.

RabbitMQ (AMQP 0-9-1 connection URI):

```csharp
using Wslc.Testcontainers.Modules.RabbitMq;

await using var rabbitmq = new RabbitMqBuilder().Build();
await rabbitmq.StartAsync();
var amqp = rabbitmq.GetConnectionString(); // amqp://user:pass@host:port/
```

Eclipse Mosquitto (MQTT URL for any MQTT client library):

```csharp
using Wslc.Testcontainers.Modules.Mosquitto;

await using var mosquitto = new MosquittoBuilder().Build();
await mosquitto.StartAsync();
var mqtt = mosquitto.GetConnectionString(); // mqtt://host:port
```

The pinned image ships a working configuration (listener 1883, `allow_anonymous true`), so the
preset supplies no config file. The builder also renders a caller-supplied endpoint with
`GetConnectionString(IPEndPoint)`. For reconnects, keepalive timeouts and last-will scenarios, see
[Fault injection](#fault-injection).

HiveMQ Community Edition (a second, JVM-based MQTT broker):

```csharp
using Wslc.Testcontainers.Modules.HiveMq;

await using var hivemq = new HiveMqBuilder().Build();
await hivemq.StartAsync();
var mqtt = hivemq.GetConnectionString(); // mqtt://host:port
```

The pinned image keeps HiveMQ's bundled allow-all extension enabled
(`HIVEMQ_ALLOW_ALL_CLIENTS=true`), so anonymous clients connect without credentials. The builder
also renders a caller-supplied endpoint with `GetConnectionString(IPEndPoint)`. For fault
scenarios, see [Fault injection](#fault-injection).

ActiveMQ Artemis (MQTT URL; anonymous by default):

```csharp
using Wslc.Testcontainers.Modules.Artemis;

await using var artemis = new ArtemisBuilder().Build();
await artemis.StartAsync();
var mqtt = artemis.GetConnectionString(); // mqtt://host:port

// Optional named user, rendered as userinfo:
await using var authenticated = new ArtemisBuilder()
    .WithCredentials("user", "secret")
    .Build();
await authenticated.StartAsync();
var authenticatedMqtt = authenticated.GetConnectionString(); // mqtt://user:secret@host:port
```

The pinned Alpine image creates its broker instance on first start and the generated
configuration exposes MQTT on 1883, so the preset supplies no `broker.xml`. Anonymous login is
enabled by default; `WithCredentials` creates a named user and includes it in the URL.

MongoDB (driver connection string; root credentials optional):

```csharp
using Wslc.Testcontainers.Modules.MongoDb;

await using var mongodb = new MongoDbBuilder().Build();
await mongodb.StartAsync();
var mongo = mongodb.GetConnectionString(); // mongodb://host:port
```

NATS (JetStream optional):

```csharp
using Wslc.Testcontainers.Modules.Nats;

await using var nats = new NatsBuilder().WithJetStream().Build();
await nats.StartAsync();
var natsUrl = nats.GetConnectionString(); // nats://host:port
```

Mailpit (SMTP capture + HTTP UI/API):

```csharp
using Wslc.Testcontainers.Modules.MailPit;

await using var mailpit = new MailPitBuilder().Build();
await mailpit.StartAsync();
var smtp = mailpit.GetSmtpEndpoint();   // host:port
var mailUi = mailpit.GetHttpEndpoint(); // http://host:port
```

RustFS (S3-compatible object storage):

```csharp
using Wslc.Testcontainers.Modules.RustFs;

await using var rustfs = new RustFsBuilder().Build();
await rustfs.StartAsync();
var s3 = rustfs.GetEndpoint(); // http://host:port; credentials via AccessKey/SecretKey
```

WireMock (HTTP API mock server; stubs and admin API on the same endpoint):

```csharp
using Wslc.Testcontainers.Modules.WireMock;

await using var wiremock = new WireMockBuilder().Build();
await wiremock.StartAsync();
var stubs = wiremock.GetEndpoint(); // http://host:port
```

Qdrant (vector database HTTP + gRPC APIs):

```csharp
using Wslc.Testcontainers.Modules.Qdrant;

await using var qdrant = new QdrantBuilder().Build();
await qdrant.StartAsync();
var httpApi = qdrant.GetEndpoint(); // http://host:port for the HTTP API
// gRPC consumers use qdrant.GetConnectEndpoint(QdrantContainer.GrpcPort).
```

ClickHouse (HTTP interface + native protocol):

```csharp
using Wslc.Testcontainers.Modules.ClickHouse;

await using var clickhouse = new ClickHouseBuilder().Build();
await clickhouse.StartAsync();
var clickHouseClient = clickhouse.GetConnectionString(); // Host=127.0.0.1;Port=<dynamic>;...
```

Vault (dev mode, fixed root token):

```csharp
using Wslc.Testcontainers.Modules.Vault;

await using var vault = new VaultBuilder().Build();
await vault.StartAsync();
var vaultAddress = vault.GetAddress(); // http://host:port for VAULT_ADDR
var rootToken = vault.RootToken;       // "root" unless WithRootToken(...) overrides it
```

Keycloak (OIDC identity provider):

```csharp
using Wslc.Testcontainers.Modules.Keycloak;

await using var keycloak = new KeycloakBuilder().Build();
await keycloak.StartAsync();
var issuer = keycloak.GetEndpoint(); // http://host:port; credentials via AdminUsername/AdminPassword
```

Elasticsearch (single-node HTTP API):

```csharp
using Wslc.Testcontainers.Modules.Elasticsearch;

await using var elasticsearch = new ElasticsearchBuilder().Build();
await elasticsearch.StartAsync();
var rest = elasticsearch.GetEndpoint(); // http://host:port
```

Kafka (single-node KRaft broker; bootstrap servers on a fixed host port):

```csharp
using Wslc.Testcontainers.Modules.Kafka;

await using var kafka = new KafkaBuilder().Build();
await kafka.StartAsync();
var bootstrapServers = kafka.GetBootstrapServers(); // 127.0.0.1:<fixed host port>
```

Kafka is the one module that reserves a **fixed** loopback host port: a broker tells clients to
reconnect to its advertised listener, so the port must be known before the container starts (a
dynamic port cannot be advertised). The runtime fails fast at `StartAsync` if that port is already
in use, so avoid starting several Kafka containers in parallel. Everything else about the module
is the usual preset: image, KRaft environment and readiness waits.

Azure Storage (Azurite, Blob + Queue + Table):

```csharp
using Wslc.Testcontainers.Modules.Azurite;

await using var azurite = new AzuriteBuilder().Build();
await azurite.StartAsync();
var storage = azurite.GetConnectionString(); // explicit Blob/Queue/Table endpoints
var blobEndpoint = azurite.GetBlobEndpoint(); // http://host:port/devstoreaccount1
```

`UseDevelopmentStorage=true` cannot be used because the host ports are dynamic; the module renders
the full connection string, including the well-known `devstoreaccount1` account.

### Azure Service Bus emulator

Review the [emulator and SQL Server license terms](https://learn.microsoft.com/en-us/azure/service-bus-messaging/test-locally-with-service-bus-emulator)
before calling `WithLicenseAccepted()`.

```csharp
using Wslc.Testcontainers.Modules.AzureServiceBus;

await using var serviceBus = new AzureServiceBusBuilder().WithLicenseAccepted().Build();
await serviceBus.StartAsync();
var messaging = serviceBus.GetConnectionString();            // ServiceBusClient
var management = serviceBus.GetManagementConnectionString(); // ServiceBusAdministrationClient
```

The pinned emulator image includes `queue.1`. You can also provision queues at runtime with
`ServiceBusAdministrationClient`. Use the management connection string for administration; it
targets a different dynamically mapped port from AMQP messaging.

The module starts a dedicated SQL Server Developer container before starting the emulator and
stops both together. A cold start pulls both images. SQL uses a generated password, which the
library redacts from captured emulator logs. Its dynamic host port is bound to Windows loopback,
not the LAN. The emulator session can reach **all Windows loopback listeners** through
`host.wslc.internal`, not just SQL Server. Use only trusted emulator images. WSL 3.0.5 or newer is
required for host loopback. SQL state is discarded on restart, even if emulator image reuse is enabled.

## Fault injection

MQTT clients behave differently when the network misbehaves: reconnects, keepalive timeouts,
last-will delivery and QoS 1 redelivery only appear when a connection drops or goes silent. The
fault relay makes that reproducible without stopping the broker, and without a helper inside the
container.

The relay is opt-in and protocol-blind. It listens on Windows loopback in front of a container
port, forwards bytes unchanged, and injects transport faults on demand. It needs no image change,
no extra container port, and no Linux capabilities. See [ADR-0009](adr/0009-fault-relay.md) for
the decision and the alternatives that were rejected.

Attach it after the broker is started, then point the client at the relay endpoint instead of the
broker:

```csharp
using Wslc.Testcontainers.Faults;
using Wslc.Testcontainers.Modules.Mosquitto;

await using var broker = new MosquittoBuilder().Build();
await broker.StartAsync();

// Dials the broker's dynamic host port once per accepted client connection.
await using var relay = FaultShim.Attach(broker.GetConnectEndpoint(MosquittoContainer.DefaultPort));

using var client = factory.CreateClient(broker.GetConnectionString(relay.Endpoint));
await client.ConnectAsync();

relay.Latency(TimeSpan.FromSeconds(2), FaultDirection.TargetToClient); // slow CONNACK
relay.Inject(FaultMode.Reset);                                          // ungraceful drop now
relay.Arm(2, FaultMode.Stall);                                          // next two connections go silent
relay.RefuseNewConnections();  // dead port: new connects are refused, live ones keep flowing
relay.AcceptNewConnections();  // rebind the same endpoint and accept again
relay.Clear();                                                          // back to normal
```

```cpp
#include <wslc/faults/fault_shim.hpp>
#include <wslc/modules/mosquitto.hpp>

auto broker = wslc::modules::MosquittoBuilder{}.Build();
broker.Start();

auto relay = wslc::faults::FaultShim::Attach(
    broker.GetConnectEndpoint(wslc::modules::MosquittoContainer::DefaultPort));
auto uri = broker.GetConnectionString(relay.Endpoint());

relay.Inject(wslc::faults::FaultMode::Reset);
relay.Clear();
broker.Dispose();
```

| Mode | What the other side observes | Use it for |
| --- | --- | --- |
| `Reset` | RST: the broker sees an ungraceful drop, so last-will fires and QoS 1 redelivers | crash paths, reconnect and redelivery |
| `Close` | A send-side shutdown on one leg only: a true half-open link | half-open detection |
| `Stall` | Bytes stop flowing while sockets stay open, so PINGREQ goes unanswered | keepalive and PINGRESP timeouts |
| `Latency` | Every chunk in the selected direction is delayed by a fixed duration | slow CONNACK/SUBACK/PUBLISH |
| `Arm(n, mode)` | The mode applies from accept time to the next `n` connections | retry storms, "first N reconnects fail" |
| `RefuseNewConnections` | New connects are refused as if the service is gone; live connections keep flowing | dead-port and retry paths without stopping the container |

`Inject` applies to connections that are already relayed and returns how many it touched; `0`
means nothing was connected, not that the fault failed. `FaultDirection` selects
`ClientToTarget`, `TargetToClient` or `Both`. `LiveConnections` is a cheap count, useful for
waiting until a client is actually attached. `RefuseNewConnections` releases the listener —
refusal is listener state, not a `FaultMode` — and `AcceptNewConnections` rebinds the same
endpoint, throwing when the port was taken while refused.

Operational rules:

- Keep the relay per test. Dispose it **before** the container; after a `StopAsync`/`KillAsync` →
  `StartAsync` cycle the mapped host port can change, so attach a new relay.
- Readiness waits target the container's direct endpoint, and the relay does not exist during
  `StartAsync`, so a broken broker cannot be masked by it.
- The direct endpoint stays usable while the relay is attached. Use it for assertions that must
  not measure the loopback hop, such as latency budgets.
- The relay never inspects or fabricates MQTT packets. Authentication rejection, maximum
  connections, keepalive negotiation and broker-side redelivery policy are broker configuration:
  set them through `ConfigureContainer` with the module's `WithFile`/`WithEnvironment` escape
  hatch. Byte duplication, reordering and bandwidth throttling are deliberately not offered,
  because they corrupt a protocol stream rather than model a network fault.

## Core concepts

| Concept | Description |
| --- | --- |
| `WslContainerBuilder` | Mutable builder. Every `With...`/`From...` mutates and returns the same builder; `Build()` snapshots. |
| `WslContainer` / `IWslContainer` | One disposable container in its own WSL session. `Build()` creates, `StartAsync()` provisions + waits. |
| `Wait` / `IWaitStrategy` | Readiness conditions. `StartAsync()` returns only after all pass. |
| `IWslProcess` | Long-running process from `StartProcess` — caller must dispose it. |
| Modules (`PostgreSqlBuilder`, `RedisBuilder`, `ValkeyBuilder`, `MariaDbBuilder`, `SqlServerBuilder`, `RabbitMqBuilder`, `MosquittoBuilder`, `HiveMqBuilder`, `ArtemisBuilder`, `MongoDbBuilder`, `NatsBuilder`, `MailPitBuilder`, `RustFsBuilder`, `WireMockBuilder`, `QdrantBuilder`, `ClickHouseBuilder`, `VaultBuilder`, `KeycloakBuilder`, `ElasticsearchBuilder`, `KafkaBuilder`, `AzuriteBuilder`) | Versioned presets: image + port + waits + connection helpers (`GetConnectionString()` / `GetEndpoint()` / `GetBootstrapServers()` / `GetBlobEndpoint()`). Prefer over hand-rolled builder chains. |

Isolation model: each `WslContainer` owns a dedicated WSL **session** with its own
storage (`%LOCALAPPDATA%\Wslc\instances\<wslc-name>\storage`), so parallel tests do
not share files, ports, or processes. Instances are named `wslc-{session}-{random}`
(ephemeral) or `wslc-reuse-<hash>` (reuse). See Architecture below.

## Image sources

```csharp
.WithImage("docker.io/library/redis:7")            // pulled on first use, cached in session storage
.FromTarball(@"C:\images\rootfs.tar", "app:test")  // import a rootfs tarball as an image
```

- If `WSLC_DEFAULT_IMAGE` is set it is used when no source is configured.
- `FromTarball` throws `WslException` when the tarball does not exist (same
  call-time check as `WithFile`/`WithVolume`); `Build()` throws when no source
  is configured. Pin tags/digests in tests; avoid `:latest` for reproducibility.

## Builder reference

| Method | Purpose / notes |
| --- | --- |
| `WithImage(image)` / `FromTarball(path, imageName?)` | Mutually exclusive source. |
| `WithCommand(cmd, params args)` | Init process command. The image ENTRYPOINT is preserved and this becomes its CMD. Modules set the image's service command (e.g. `mongod`, `nats-server`) — do not override it for modules. |
| `WithKeepAliveShell()` | Runs a keep-alive shell as the init process instead of a service command; use it for a container you drive only through `ExecAsync`/`StartProcess`. A container needs `WithCommand` or this — `Build()` throws when neither is set (WSLC never runs the image ENTRYPOINT/CMD automatically). |
| `WithWorkingDirectory(path)` | Working dir for init + execs. |
| `WithEnvironment(k, v)` / `WithEnvironmentVariables(dict)` | Scoped to container processes only. Names must be `[_A-Za-z][_A-Za-z0-9]*`. Inside every container `WSLC_SESSION_ID`, `WSLC_INSTANCE_ID`, `WSLC_OWNER_PID`, `WSLC_CREATED_AT` are also set. |
| `WithPort(containerPort)` / `WithPort(port, bindAddress)` / `WithPort(port, IPAddress)` | Declare each Linux TCP port you probe or connect to. Host port is dynamic (`0` → runtime-assigned); resolve the address and port with `GetConnectEndpoint(containerPort)`. UDP mappings are not supported — the WSLC runtime returns `E_NOTIMPL` for them. The Windows side binds loopback (`127.0.0.1`) by default; pass a bind address (e.g. `"0.0.0.0"` or `IPAddress.Any`) to override. TCP/HTTP readiness probes honor the configured bind address. |
| `WithPort(port, hostPort)` / `WithPort(port, hostPort, bindAddress)` | Reserve a specific Windows host port instead of a dynamic one. Use it for services that must advertise the address clients reach them on (e.g. Kafka's advertised listener); `StartAsync` fails if the host port is already in use. |
| `WithNetworkingMode(mode)` | `Bridged` (default) or `Isolated` (no NIC — full isolation; no ports or network waits allowed; the only containment mode this library exposes). |
| `WithCpuCount(n)` / `WithMemoryMegabytes(n)` | Caps for the session VM (megabytes). Unset falls back to `WSLC_CPU_COUNT`/`WSLC_MEMORY_MEGABYTES` when set, otherwise the runtime default. |
| `WithScratchVolume(name, containerPath, sizeBytes, ...)` | Session VHD volume (native ext4, recreated empty every start). Prefer over bind mounts when data must not be exposed as Windows host files (the VHD still lives under the session storage directory). |
| `WithWaitStrategy(s)` | Add a readiness condition. All must pass, run sequentially. |
| `WithFile(hostPath, containerPath)` | Copy one Windows **file** (≤1 GiB, must exist) to an absolute Linux dest at startup. |
| `WithVolume(host, container)` / `WithVolume(..., VolumeAccess)` | Mount an existing Windows **directory** (host, container order, like `docker run -v`). Prefer read-only unless the test must write back. |
| `WithReuse(true)` | Keep session storage (and cached images) between runs; name is a config hash. Disabled under CI unless `WSLC_REUSE_IN_CI=1`. See `reuse.md`. |
| `WithReadinessTimeout(t)` | Whole-`StartAsync` budget. Must be ≥ sum of wait timeouts (validated at `Build()`). Default 120 s. Module builders set per-wait timeouts with `WithWaitTimeout(t)` and derive startup as `2*t+30 s`. |
| `WithStopTimeout(t)` | Grace period after SIGTERM before the runtime kills the init process, used by `StopAsync`/`DisposeAsync`. Between 1 s and 24 h; default 10 s. The process-exit cleanup hook stays capped at 2 s. |

## Lifecycle and cleanup

```csharp
await using var container = new WslContainerBuilder()
    .WithImage("docker.io/library/alpine:latest")
    .Build();

await container.StartAsync();
// ... tests ...
await container.StopAsync();  // optional: stop but keep storage
 // DisposeAsync: stop + terminate session + delete ephemeral storage
```

- `StartAsync()` may be called again after `StopAsync()`. Ephemeral instances restart with
  clean storage; `WithReuse(true)` instances reuse the session VHD (cached images) and only
  their scratch volumes are recreated empty.
- `WithStopTimeout(t)` sets how long a graceful stop waits for the init process after SIGTERM
  (default 10 s; 1 s–24 h). The process-exit cleanup hook intentionally stays at 2 s.
- `KillAsync()` sends SIGKILL to the init process — an abrupt crash with no SIGTERM phase and
  no stop-timeout grace (C++: `Kill`). Storage is preserved as with `StopAsync()`, so a
  subsequent `StartAsync()` re-provisions the same instance: the crash/rebirth pattern for
  fault tests. A service that would shut down cleanly on SIGTERM skips its shutdown path —
  that is the point of the kill.
- Lifecycle calls are serialized; `Exec`/`Copy`/`StartProcess` issued concurrently
  with `DisposeAsync` fail fast instead of corrupting state.
- A process-exit hook does best-effort cleanup on crash; next `StartAsync()` reaps
  orphaned ephemeral storage from dead owners (PID-recycling safe, 7-day grace for
  corrupt metadata). Reuse storage is never auto-reaped — see `reuse.md` and
  `WslResourceReaper.CleanupAsync()` / `PurgeReuseAsync()` /
  `CleanupIncludingReuseAsync()`.
- Storage root is `%LOCALAPPDATA%\Wslc` (`WSLC_DATA_DIRECTORY` overrides). Only
  `wslc-*` directories are ever touched.

## Readiness (`Wait`)

`StartAsync()` throws `WslReadinessException` when a strategy never passes. Call
`ex.Describe()` and dump `SubscribeLogs()` — see `troubleshooting.md`.

```csharp
using Wslc.Testcontainers.Waiting;

.WithWaitStrategy(Wait.ForWsl().UntilTcpPortIsOpen(5432))
.WithWaitStrategy(Wait.ForWsl().UntilHttpRequestSucceeds("/health", 8080))
.WithWaitStrategy(Wait.ForWsl().UntilProcessIsRunning("postgres"))
.WithWaitStrategy(Wait.ForWsl().UntilProcessExits("migration"))
.WithWaitStrategy(Wait.ForWsl().UntilMessageIsLogged("database system is ready"))
.WithWaitStrategy(Wait.ForWsl().UntilFileExists("/tmp/ready"))
```

Options and composition:

```csharp
var strategy = Wait.ForWsl()
    .WithTimeout(TimeSpan.FromSeconds(60))           // per-strategy (default from WSLC_TIMEOUT or 60 s)
    .WithRetryInterval(TimeSpan.FromMilliseconds(200))
    .UntilTcpPortIsOpen(5432)
    .And(Wait.ForWsl().UntilMessageIsLogged("ready to accept connections"));
```

Rules that bite:

- `WithPort(n)` every port you probe — `GetConnectEndpoint(n)` throws `WslNetworkException`
  for an undeclared/unassigned port, and `WslException` before `StartAsync()`.
- `And(...)` flattens nested composites and keeps the left operand's timeout, which bounds the
  whole sequence: two composed 60 s waits get a 60 s budget, not 120 s. Set the budget on the
  left operand. The composite keeps the left retry interval too, but it does not poll itself —
  each child keeps its own interval.
- Custom conditions: `Until("name", (target, ct) => ...)` polls a delegate. Exceptions are not
  retried: `OperationCanceledException` becomes a `WslReadinessException` timeout unless the
  caller cancelled, and other exceptions surface from `StartAsync` as `WslProvisioningException`
  (original as `InnerException`). Use `WithTimeout`/`WithRetryInterval` to bound and pace it.
- `WithReadinessTimeout` ≥ sum of wait timeouts. A 5 s strategy inside a 120 s startup
  still fails at 5 s.
- `UntilMessageIsLogged` is ordinal substring, case-sensitive, ignores `LogSource.System`
  diagnostics (no regex). Postgres needs `occurrences: 2` — the entrypoint logs readiness
  once from a temp init server before the real one (handled by `PostgreSqlBuilder`).
- `UntilHttpRequestSucceeds(pathAndQuery, port)` needs an absolute path (`/health`),
  not a URL; 2xx–4xx succeed, 5xx retry.
- File/container paths must be absolute Linux paths (`/tmp/ready`).

## Ports and connecting

Host ports are dynamic by default. Never hardcode them unless you deliberately reserved a fixed
one with `WithPort(port, hostPort)`:

```csharp
var endpoint = postgres.GetConnectEndpoint(PostgreSqlContainer.DefaultPort);
var connectionString =
    $"Host={endpoint.Address};Port={endpoint.Port};Username=postgres;Password=secret";
// endpoint.Address is the mapping's bind address; wildcard/default bindings resolve to
// loopback (127.0.0.1 for 0.0.0.0, ::1 for ::).
```

- `GetConnectEndpoint(containerPort)` returns an `IPEndPoint`: the runtime-assigned
  host port plus the address the mapping is actually bound to (IPv4 `127.0.0.1` for
  `0.0.0.0`, IPv6 `::1` for `::`). Mappings are TCP-only because the WSLC runtime
  returns `E_NOTIMPL` for UDP.
- Only declared ports are mapped; by default each `WslContainer` gets a dynamic host port so
  parallel tests never collide. `WithPort(port, hostPort)` reserves a fixed one instead and
  `StartAsync` fails fast if it is taken. UDP mapping support must come from the runtime.
- The Windows side binds loopback (`127.0.0.1`) by default. Override it only when you
  need LAN exposure, e.g. `WithPort(8080, "0.0.0.0")` or `WithPort(8080, IPAddress.Any)`.
- Published ports are reachable via loopback from Windows. Treat them as test-only
  listeners, not public endpoints.

## Networking modes, resources, named volumes

```csharp
// Fully offline container: no NIC, no ports, no egress. Drive it via Exec/Copy.
await using var offline = new WslContainerBuilder()
    .WithImage("docker.io/library/alpine:latest")
    .WithNetworkingMode(ContainerNetworkMode.Isolated)
    .Build();

// Bounded session VM + loopback-only port + native-Linux scratch disk.
await using var agent = new WslContainerBuilder()
    .WithImage("my-registry/agent:latest")
    .WithCpuCount(2)
    .WithMemoryMegabytes(2048)
    .WithPort(8080, "127.0.0.1")
    .WithScratchVolume("scratch", "/scratch", sizeBytes: 10UL * 1024 * 1024 * 1024)
    .Build();
```

- `Isolated` rejects `WithPort` and TCP/HTTP waits at `Build()` time —
  use process/log/file waits instead.
- Scratch VHD volumes are ext4 inside the session VM (no VirtioFS/Windows round-trip)
  and are recreated empty on every start: size-limited scratch, not persistence.
  They are never exposed as Windows host files, but the backing VHD does live under
  the session storage directory. Volume names must be unique per container.
- `WithCpuCount`/`WithMemoryMegabytes` cap the session VM; they are part of the reuse hash.

## Egress policy (not offered)

The library cannot enforce a destination allowlist on this runtime, so it does not
expose an API that pretends to:

- Containers start without `CAP_NET_ADMIN`. The runtime seeds a Docker-like default
  capability set minus network admin.
- `Microsoft.WSL.Containers` 3.0.5 and later exposes `CapabilityAdditions` and
  `CapabilityDrops` on container settings. Computer policy can block additions, and
  container creation then fails with `WSLC_E_CAPABILITY_ADDITIONS_DISABLED`. This library
  does not expose capability controls.
- The SDK exposes ingress settings (`PortMappings`, `NetworkingMode`, `Networks`) but no
  outbound policy. Egress can therefore only be enforced by the runtime outside the
  container's security context. No SDK API provides that today.

Until the runtime provides it, the only enforced containment this library offers is
`WithNetworkingMode(Isolated)`: no NIC, so neither egress nor ingress is possible. Drive
the workload from the outside with `Exec`/`Copy`/`Logs`. If a runtime-side policy API
appears, egress belongs there, not inside the container.

## Exec, processes, files, logs

```csharp
// One-shot command; captures exit code + stdout/stderr (each capped ~1 MiB).
ExecResult r = await container.ExecAsync("ps", ["aux"]);
r.EnsureSuccess(); // throws WslProcessException with truncated output on failure

// Shell script via /bin/sh -c: pipelines, redirection, globbing, builtins.
ExecResult sh = await container.ExecShellAsync("ps aux | grep app | wc -l");

// With options (env, cwd, stdin, timeout). Pass null for arguments/options to use defaults.
var r2 = await container.ExecAsync("psql", ["-c", "SELECT 1"], new ExecOptions
{
    Environment = new Dictionary<string, string> { ["PGPASSWORD"] = "secret" },
    WorkingDirectory = "/tmp",
    StandardInput = "optional stdin text",
    Timeout = TimeSpan.FromSeconds(30),
}, CancellationToken.None);

// Long-running process. ProcessOptions carries working directory + environment only.
IWslProcess proc = container.StartProcess("sleep", ["3600"]);
Console.WriteLine(proc.Id);
await proc.KillAsync();          // SIGTERM → SIGKILL
await proc.DisposeAsync();       // must dispose; container also kills leftovers on Stop/Dispose

// Files (≤1 GiB each way; container paths must be absolute Linux paths)
await container.CopyToAsync(@".\fixtures\app.conf", "/etc/app/app.conf");
await container.CopyFromAsync("/var/log/app.log", @".\artifacts\app.log");

// Logs: infinite stream — always bound it (CTS or LogDumper).
using var cts = new CancellationTokenSource(TimeSpan.FromSeconds(3));
await foreach (var line in container.SubscribeLogs(cts.Token))
    Console.WriteLine(line.ToString());

// Bounded tail snapshot (never blocks): the right first look after a failure.
var recent = container.GetRecentLogs(100);

// One-liner without an xUnit dependency: dumps the OLDEST 100 lines of the stream.
using Wslc.Testcontainers.Testing;
await LogDumper.DumpHeadAsync(container.SubscribeLogs(ct), output.WriteLine, maxLines: 100, ct);
```

Notes:

- `ExecAsync` timeout throws `WslTimeoutException` and kills the process.
- `StartProcess` takes `ProcessOptions` (working directory + environment only); `StandardInput`/`Timeout` exist only on `ExecOptions` for `ExecAsync`, and passing an `ExecOptions` with either set to `StartProcess` throws `ArgumentException`.
- `CopyToAsync` requires the host file to exist; `CopyFromAsync` creates parent dirs.
- Init-process output, exec output and `StartProcess` output all flow through `SubscribeLogs()`.

## Volumes — copy for isolation, mount for large read-only data

```csharp
// Seed config at startup (no host write-back):
.WithFile(@"./fixtures/app.conf", "/etc/app/app.conf")

// Share a directory only when the test needs live file exchange:
.WithVolume(@"C:\data\in", "/workspace/in")                       // read-write
.WithVolume(@"C:\data\in", "/workspace/in", VolumeAccess.ReadOnly)
.WithVolume(@"C:\data\seed", "/seed", VolumeAccess.ReadOnly)       // preferred for fixtures
```

Under the hood mounts use VirtioFS (`/mnt` → bind mount into the container).
For databases prefer named data to stay inside the VM. For fixtures choose by
semantics, not only speed:

- **Writable mount**: only for live exchange. It is a host write path and the main
  host-escape surface — never mount `C:\` or a repo root writable in agent scenarios.
- **Read-only mount**: fine for large fixture trees read many times; it avoids the
  startup copy but still exposes the host paths read-only.
- **`WithFile`/`CopyToAsync`**: best when the container must not see or mutate the host
  path, and for repeated reads: the file lives on the container filesystem.

Measured locally with WSLC 3.0.3 (256 MiB file, warm cache): a bind-mount read took
~0.5–0.8 s; `CopyToAsync` took ~1.3–1.7 s plus ~0.08 s per in-VM read (~3 GiB/s). Mount
wins for a single pass; copy wins when the fixture is read repeatedly and keeps the host
path out of the container.

## xUnit patterns

`examples/Postgres.Tests/` is the reference: one shared container per collection,
reset state per test.

```csharp
// Fixture: share one Postgres for the whole collection (~60–120 s cold start).
public sealed class PostgresFixture : IAsyncLifetime
{
    private readonly PostgreSqlContainer _postgres = new PostgreSqlBuilder()
        .WithImage("docker.io/library/postgres:15-alpine")
        .Build();

    public string ConnectionString => _postgres.GetConnectionString();
    public DbConnectionProvider Provider => new(ConnectionString);

    public ValueTask InitializeAsync() => new(_postgres.StartAsync());
    public ValueTask DisposeAsync() => _postgres.DisposeAsync();
}

[CollectionDefinition(Name)] public sealed class PostgresCollection : ICollectionFixture<PostgresFixture> { }
```

```csharp
[Collection(PostgresCollection.Name)]
public sealed class CustomerServiceTest
{
    [Fact] // or [IntegrationFact] when gating on WSLC_RUN_INTEGRATION=1
    public async Task ShouldReturnTwoCustomers()
    {
        await new CustomerService(_fixture.Provider)
            .ResetAsync(TestContext.Current.CancellationToken); // DROP/CREATE per test
        // ... arrange/act/assert ...
    }
}
```

Guidance:

- Share one container per `[Collection]`, reset with `TRUNCATE`/`DROP TABLE` per test
  (see `CustomerService.ResetAsync`). One container per test class is too slow for
  Postgres; reuse (`WithReuse(true)`) is only safe locally with a reset, never as a
  substitute for the reset.
- Gate real-runtime tests with `[IntegrationFact]` (`WSLC_RUN_INTEGRATION=1`) so unit
  runs stay green on machines without WSL. See `IntegrationFactAttribute` and
  `troubleshooting.md`.
- On failure dump `ex.Describe()` + `container.GetRecentLogs(100)` (bounded tail) + builder chain.
- `ConfigureContainer(b => b.WithReuse(true).WithReadinessTimeout(...))` is the
  escape hatch for core settings a module does not expose (extra ports/waits/volumes).

## Configuration

| Variable | Meaning (code-level builder wins) |
| --- | --- |
| `WSLC_TIMEOUT` | Default wait timeout (seconds or `TimeSpan`). Default 60 s. |
| `WSLC_DATA_DIRECTORY` | Storage root. Default `%LOCALAPPDATA%\Wslc`. Snapshotted on first use. |
| `WSLC_DEFAULT_IMAGE` | Image used when none is configured. |
| `WSLC_REUSE` | `1`/`true` enables reuse by default. |
| `WSLC_CLEANUP` | `0`/`false` disables automatic cleanup + orphan reaper. |
| `WSLC_REUSE_IN_CI` | `1`/`true` allows reuse under CI (otherwise forced off). |
| `WSLC_SESSION_ID` | Overrides session id in `wslc-{session}-{random}` names. Snapshotted per process. |
| `WSLC_CPU_COUNT` | Default session CPU cap (integer) when a builder omits `WithCpuCount`. |
| `WSLC_MEMORY_MEGABYTES` | Default session memory cap in MB when a builder omits `WithMemoryMegabytes`. |

Truthy = `1/true/yes/on`; falsy = `0/false/no/off` (case-insensitive). Anything else
is treated as unset.

## Architecture (why tests are isolated)

From the [WSLC architecture deep dive](https://devblogs.microsoft.com/commandline/wslc-architecture-deep-dive/)
(`Microsoft.WSL.Containers` 3.1.0, `wslcsdk.h`):

- **Session model.** `wslservice.exe` (privileged) spawns one `wslcsession.exe` per
  session running as the calling user. WSLC creates **one session per container**
  (`SessionSettings(Name, storagePath)`), so sessions live in different processes
  with a reduced-privilege boundary. A kernel/container exploit is scoped to that
  session's VM, not to all test containers.
- **Storage.** Each session has its own storage VHD (`.../instances/<name>/storage`).
  Windows-path volumes are VirtioFS shares (mounted under `/mnt` in the VM, then bind-
  mounted into the container). `WithScratchVolume` provisions a scratch VHD
  volume instead: native ext4 inside the VM, recreated empty every start.
- **Networking ("Consommé").** VM traffic goes as Ethernet frames over a virtio queue
  to a user-mode Windows process that provides DNS, TCP/UDP routing and port mapping.
  Egress leaves Windows **as the session owner**, so VPNs/firewalls see it as a normal
  user process. WSLC defaults to `ContainerNetworkMode.Bridged` with dynamic TCP port
  mappings onto Windows loopback (optionally pinned with a bind address);
  `WithNetworkingMode(Isolated)` removes the NIC, and it is the only containment mode this
  library exposes. `Microsoft.WSL.Containers` 3.1.0 exposes no egress policy API.
  Containers start without `CAP_NET_ADMIN`; the SDK exposes capability additions and drops
  (3.0.5 and later), and computer policy can block additions. The SDK also exposes
  session-scoped container networks, network aliases, static addresses, host loopback, and
  runtime network connect and disconnect on WSL 3.1.0 or later. The native SDK also exposes
  deferred init-process IO callbacks through `WSLC_CONTAINER_START_FLAG_DEFER_IO_CALLBACKS`
  and `WslcActivateContainerIOCallbacks`. Only the Azure Service Bus emulator module uses host
  loopback; these SDK features are not exposed as general builder options.

## Agent containment note

The defaults above are for **trusted test dependencies**, not untrusted agents.
Bridged networking gives the container full egress (internet, LAN and host-side
services); any `WithVolume` gives it a write path onto Windows; processes run as the
container's default user (root in most images) with no seccomp or user-namespace controls,
and this library exposes no capability controls.

If you run agent-generated code, contain it so it can only interact with the API
that invoked it:

1. **Strongest: no network.** `WithNetworkingMode(Isolated)` removes the NIC entirely.
   Drive the agent via `ExecAsync`/`StartProcess`/`CopyTo`/`CopyFrom`/`SubscribeLogs`.
   This is also the only containment this library offers; an egress allowlist is not
   available (see [Egress policy](#egress-policy-not-offered)).
2. **No mounts by default.** Seed with `WithFile`/`CopyToAsync`, extract with
   `CopyFromAsync`; for scratch that must not be exposed as Windows host files use
   `WithScratchVolume`; if a bind mount is unavoidable use `VolumeAccess.ReadOnly` on the
   narrowest directory. Never mount a repo root or `C:\` writable.
3. **Bound the blast radius.** `WithCpuCount`/`WithMemoryMegabytes`, minimal pinned-digest
   image, minimal `WithCommand`, per-run short-lived tokens (never host credentials
   in `WithEnvironment`).
4. **Observe.** `SubscribeLogs` + `Exec` audit trail is your record; `DisposeAsync`
   destroys the session VHD/scratch on completion.

Not exposed as general builder options: session-scoped container networks, network aliases, static
addresses, capability additions and drops, host loopback, and custom bind defaults beyond
per-port `bindAddress`. Not exposed by the SDK in `Microsoft.WSL.Containers` 3.1.0: non-root
users, seccomp profiles, user namespaces, read-only rootfs, image signing, or any outbound
network policy. Capability additions and drops are exposed by the SDK, but computer policy
can block additions and this library does not wrap them. Until those gaps close, treat
`Isolated` and mount/port hygiene as layered defenses, and re-evaluate before trusting
agents with production-adjacent access.
