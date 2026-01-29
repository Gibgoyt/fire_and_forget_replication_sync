# Random Ahh Test To Show Replication Sync:



# Curl Logs:

```bash
[ahmed@admin opencode]$ curl -X GET https://bigchungus.<REDACTED>/api/v1/items | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     16 100     16   0      0     19      0                              0
{
  "items": []
}
[ahmed@admin opencode]$ curl -X GET https://smallchungus.<REDACTED>/api/v1/items | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     16 100     16   0      0     14      0   00:01   00:01             14
{
  "items": []
}
[ahmed@admin opencode]$ curl -X POST https://bigchungus.<REDACTED>/api/v1/items -d '{"name":"test_1"}' | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     48 100     31 100     17     28     15   00:01   00:01             44
{
  "id": 1,
  "name": "test_1"
}
[ahmed@admin opencode]$ curl -X GET https://bigchungus.<REDACTED>/api/v1/items | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     53 100     53   0      0     68      0                              0
{
  "items": [
    {
      "id": 1,
      "name": "test_1"
    }
  ]
}
[ahmed@admin opencode]$ curl -X GET https://smallchungus.<REDACTED>/api/v1/items | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     53 100     53   0      0     48      0   00:01   00:01             49
{
  "items": [
    {
      "id": 1,
      "name": "test_1"
    }
  ]
}
[ahmed@admin opencode]$ curl -X POST https://smallchungus.<REDACTED>/api/v1/items -d '{"name":"test_2"}' | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     48 100     31 100     17     50     27                              0
{
  "id": 2,
  "name": "test_2"
}
[ahmed@admin opencode]$ curl -X GET https://smallchungus.<REDACTED>/api/v1/items | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     92 100     92   0      0    146      0                              0
{
  "items": [
    {
      "id": 1,
      "name": "test_1"
    },
    {
      "id": 2,
      "name": "test_2"
    }
  ]
}
[ahmed@admin opencode]$ curl -X GET https://bigchungus.<REDACTED>/api/v1/items | jq
  % Total    % Received % Xferd  Average Speed  Time    Time    Time   Current
                                 Dload  Upload  Total   Spent   Left   Speed
100     92 100     92   0      0    119      0                              0
{
  "items": [
    {
      "id": 1,
      "name": "test_1"
    },
    {
      "id": 2,
      "name": "test_2"
    }
  ]
}
[ahmed@admin opencode]$ 
```

# BigChungus Port <SYNC_PORT_REDACTED> TCP DUMP

```bash
[splitdo@ubuntu-32gb-hel1-1 db_replication_sync]$ ./scripts/sync_tcp_dump.sh
tcpdump: data link type LINUX_SLL2
tcpdump: verbose output suppressed, use -v[v]... for full protocol decode
listening on any, link-type LINUX_SLL2 (Linux cooked v2), snapshot length 262144 bytes
09:07:20.823406 eth0  Out IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [S], seq 829700160, win 64960, options [mss 1160,sackOK,TS val 1622805229 ecr 0,nop,wscale 7], length 0
09:07:20.827822 eth0  In  IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [S.], seq 3611102500, ack 829700161, win 65160, options [mss 1460,sackOK,TS val 4013551997 ecr 1622805229,nop,wscale 7], length 0
09:07:20.827870 eth0  Out IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 1, win 508, options [nop,nop,TS val 1622805234 ecr 4013551997], length 0
09:07:20.827942 eth0  Out IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [P.], seq 1:33, ack 1, win 508, options [nop,nop,TS val 1622805234 ecr 4013551997], length 32
09:07:20.827991 eth0  Out IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [F.], seq 33, ack 1, win 508, options [nop,nop,TS val 1622805234 ecr 4013551997], length 0
09:07:20.828465 eth0  In  IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [.], ack 33, win 509, options [nop,nop,TS val 4013551999 ecr 1622805234], length 0
09:07:20.869442 eth0  In  IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [.], ack 34, win 509, options [nop,nop,TS val 4013552040 ecr 1622805234], length 0
09:07:20.914833 eth0  In  IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [F.], seq 1, ack 34, win 509, options [nop,nop,TS val 4013552085 ecr 1622805234], length 0
09:07:20.914859 eth0  Out IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 2, win 508, options [nop,nop,TS val 1622805321 ecr 4013552085], length 0
09:07:46.430229 eth0  In  IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [S], seq 1385041201, win 64240, options [mss 1460,sackOK,TS val 4013577595 ecr 0,nop,wscale 7], length 0
09:07:46.430266 eth0  Out IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [S.], seq 328463598, ack 1385041202, win 65436, options [mss 1160,sackOK,TS val 1622830836 ecr 4013577595,nop,wscale 7], length 0
09:07:46.431723 eth0  In  IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 1, win 502, options [nop,nop,TS val 4013577601 ecr 1622830836], length 0
09:07:46.431796 eth0  In  IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [P.], seq 1:33, ack 1, win 502, options [nop,nop,TS val 4013577602 ecr 1622830836], length 32
09:07:46.431808 eth0  Out IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [.], ack 33, win 511, options [nop,nop,TS val 1622830838 ecr 4013577602], length 0
09:07:46.431847 eth0  In  IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [F.], seq 33, ack 1, win 502, options [nop,nop,TS val 4013577602 ecr 1622830836], length 0
09:07:46.472485 eth0  Out IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [.], ack 34, win 511, options [nop,nop,TS val 1622830879 ecr 4013577602], length 0
09:07:46.518791 eth0  Out IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [F.], seq 1, ack 34, win 511, options [nop,nop,TS val 1622830925 ecr 4013577602], length 0
09:07:46.519191 eth0  In  IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 2, win 502, options [nop,nop,TS val 4013577689 ecr 1622830925], length 0
```

# BigChungus Server Logs

```bash
[splitdo@ubuntu-32gb-hel1-1 db_replication_sync]$ ./server
🔐 Database Replication Sync Server
===================================

🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
🖥️ Server Configuration:
   Local Server:  bigchungus.<DOMAIN_REDACTED> (<BIGCHUNGUS_IPv4_REDACTED>)
   HTTP Port:     <HTTP_PORT_REDACTED>
   Sync Port:     <SYNC_PORT_REDACTED>
   Remote Server: smallchungus.<DOMAIN_REDACTED> (<SMALL_CHUNGUS_IPv4_REDACTED>)

⚠️ Shared memory already exists - cleaning up old instance
✅ Shared memory destroyed
✅ Shared state initialized with default values
✅ Shared memory created successfully
✅ Shared state initialized with default values
🍴 Forking sync process...
✅ Sync process forked successfully (PID: 2816293)
🚀 Starting main HTTP server process
🔄 Child process starting sync server
🚀 Starting sync process (PID: 2816293)
🔄 SYNC: Initializing sync process with enhanced logging
🆕 SYNC: Version 2.0 - FIXED DATABASE CONTEXT BUG
🐛 SYNC: Debug mode: DISABLED
📝 SYNC: Verbose logging: ENABLED
🔒 SYNC PROCESS ISOLATION VERIFICATION:
   ├── Sync Process PID: 2816293
   ├── Parent HTTP PID: 2816286
   ├── Process Group ID: 2816286
   ├── Session ID: 2816031
   └── Own Address Space: ✅ Isolated (fork-based)
🌐 SYNC: Detecting server configuration...
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
🚀 Starting HTTP server process (PID: 2816286)
   Server: bigchungus.<DOMAIN_REDACTED> (<BIGCHUNGUS_IPv4_REDACTED>)
✅ Items database initialized successfully (next_id: 1)
✅ HTTP server will signal sync process via shared memory
🚀 Items API server listening on port <HTTP_PORT_REDACTED> (SSL: Yes)
✅ HTTP server started successfully
🔄 Running HTTP server event loop...
✅ Server is now ready to accept connections on https://bigchungus.<REDACTED>
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
🖥️ Server Configuration:
   Local Server:  bigchungus.<DOMAIN_REDACTED> (<BIGCHUNGUS_IPv4_REDACTED>)
   HTTP Port:     <HTTP_PORT_REDACTED>
   Sync Port:     <SYNC_PORT_REDACTED>
   Remote Server: smallchungus.<DOMAIN_REDACTED> (<SMALL_CHUNGUS_IPv4_REDACTED>)

🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
🔧 Sync protocol initialized for BIGCHUNGUS
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <BIGCHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <BIGCHUNGUS_IPv4_REDACTED>
✅ Detected server type: BIGCHUNGUS
📋 SYNC: Server configuration detected:
   Local Server:  bigchungus.<DOMAIN_REDACTED> (<BIGCHUNGUS_IPv4_REDACTED>)
   Remote Target: smallchungus.<DOMAIN_REDACTED> (<SMALL_CHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED>)
   Sync Port:     <SYNC_PORT_REDACTED>
🔧 SYNC: Target verified - sending to remote server's local IP
💾 SYNC: Initializing database context for sync process...
✅ Items database initialized successfully (next_id: 1)
✅ SYNC: Database context initialized successfully for sync process
👂 Starting sync server on 0.0.0.0:<SYNC_PORT_REDACTED> (all interfaces)
✅ Sync server listening on 0.0.0.0:<SYNC_PORT_REDACTED>
🔄 Running sync event loop (fire-and-forget mode)...
✅ Sync process is ready (no startup dependencies)
🔄 SYNC: Starting main event loop with TCP server and queue monitoring
📥 GET /api/v1/items
📥 POST /api/v1/items
✅ Item created: ID=1, Name='test_1'
🔄 SYNC: Queuing CREATE for item 1 ('test_1')
📋 Queued sync: op=C, id=1, name='test_1'
✅ SYNC: CREATE queued for sync process
📤 SYNC: Processing queued operation - op=C, id=1, name='test_1'
📊 SYNC: Message dequeued successfully from shared memory
🔧 SYNC: Creating CREATE message for item 1
📝 SYNC: CREATE message - id=1, name='test_1', name_len=6
✅ SYNC: Message created successfully (32 bytes, CRC32: 0x4A4F14BB)
🔍 SYNC OUTGOING MESSAGE DUMP:
   ├── Magic: 0xDEADBEEF (expected: 0xDEADBEEF)
   ├── Version: 1 (expected: 1)
   ├── Operation: C (CREATE)
   ├── Reserved: 0x0000
   ├── Item ID: 1
   ├── Name Length: 6
   ├── Name: 'test_1'
   ├── CRC32: 0x4A4F14BB
   └── Total Size: 32 bytes
📡 SYNC: Attempting to connect to <SMALL_CHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED>
🔄 SYNC: Connection attempt starting...
🔄 SYNC: Connection attempt 1/5 to <SMALL_CHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED>
🔗 SYNC: Connecting to <SMALL_CHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED> (timeout: 5s)...
✅ SYNC: Connected successfully after 1 attempts
📤 SYNC: Sending message over TCP connection
✅ SYNC: Message sent successfully (32 bytes)
🔌 SYNC: Closing TCP connection
✅ SYNC: Message transmitted successfully to remote server
📋 SYNC: Message details - magic=0xDEADBEEF, version=1, op=C, id=1
✅ SYNC: Message processing complete (total processed: 1)
📥 GET /api/v1/items
🔗 SYNC: Incoming connection from <SMALL_CHUNGUS_IPv4_REDACTED>:34766
📥 SYNC: Received valid message from <SMALL_CHUNGUS_IPv4_REDACTED>
🔍 SYNC RECEIVED MESSAGE DUMP:
   ├── Magic: 0xDEADBEEF (expected: 0xDEADBEEF)
   ├── Version: 1 (expected: 1)
   ├── Operation: C (CREATE)
   ├── Reserved: 0x0000
   ├── Item ID: 2
   ├── Name Length: 6
   ├── Name: 'test_2'
   ├── CRC32: 0x0ED1E272
   └── Total Size: 32 bytes
📥 SYNC: Processing received message - op=C, id=2, name_len=6
🔍 SYNC: Message validation - magic=0xDEADBEEF, version=1, crc32=0x0ED1E272
📊 SYNC: Message size: 32 bytes (expected: 32)
🔒 SYNC: Attempting non-blocking database access...
✅ SYNC: Database lock acquired for sync operation
🚀 SYNC: Starting fire-and-forget database operation...
🔄 SYNC: Fire-and-forget CREATE - id=2, name='test_2'
💾 SYNC: [VERSION 2.2] Executing REAL database write (MUTEX ALREADY HELD)
💾 SYNC: Starting database transaction (mutex already held)...
💾 SYNC: Writing item to database - ID=2, Name='test_2'
💾 SYNC: Updating next_id to 3
💾 SYNC: Committing database transaction...
✅ SYNC: Item successfully written to database: ID=2, Name='test_2'
💾 SYNC: [VERSION 2.2] Database write completed with result: 0
✅ SYNC: Fire-and-forget CREATE successful - item 2 'test_2'
🔓 SYNC: Releasing database lock for HTTP operations...
✅ SYNC: Database available for HTTP requests
✅ SYNC: Message processed successfully
📥 GET /api/v1/items
📊 SYNC: Status - Loop iteration 1000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%
📊 SYNC: Status - Loop iteration 2000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%
📊 SYNC: Status - Loop iteration 3000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%
📊 SYNC: Status - Loop iteration 4000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%
```

# SmallChungus TCP Dump on <SYNC_PORT_REDACTED> Sync Port

```bash
[splitdo@hel-2 db_replication_sync]$ ./scripts/sync_tcp_dump.sh
[sudo] password for splitdo: 
tcpdump: data link type LINUX_SLL2
tcpdump: verbose output suppressed, use -v[v]... for full protocol decode
listening on any, link-type LINUX_SLL2 (Linux cooked v2), snapshot length 262144 bytes
09:06:56.819581 eth0  In  IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [S], seq 829700160, win 64960, options [mss 1160,sackOK,TS val 1622805229 ecr 0,nop,wscale 7], length 0
09:06:56.819625 eth0  Out IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [S.], seq 3611102500, ack 829700161, win 65160, options [mss 1460,sackOK,TS val 4013551997 ecr 1622805229,nop,wscale 7], length 0
09:06:56.821144 eth0  In  IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 1, win 508, options [nop,nop,TS val 1622805234 ecr 4013551997], length 0
09:06:56.821144 eth0  In  IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [P.], seq 1:33, ack 1, win 508, options [nop,nop,TS val 1622805234 ecr 4013551997], length 32
09:06:56.821199 eth0  Out IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [.], ack 33, win 509, options [nop,nop,TS val 4013551999 ecr 1622805234], length 0
09:06:56.821225 eth0  In  IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [F.], seq 33, ack 1, win 508, options [nop,nop,TS val 1622805234 ecr 4013551997], length 0
09:06:56.862180 eth0  Out IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [.], ack 34, win 509, options [nop,nop,TS val 4013552040 ecr 1622805234], length 0
09:06:56.907569 eth0  Out IP static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED> > static.135.94.42.77.clients.your-server.de.59434: Flags [F.], seq 1, ack 34, win 509, options [nop,nop,TS val 4013552085 ecr 1622805234], length 0
09:06:56.908011 eth0  In  IP static.135.94.42.77.clients.your-server.de.59434 > static.125.10.167.89.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 2, win 508, options [nop,nop,TS val 1622805321 ecr 4013552085], length 0
09:07:22.417776 eth0  Out IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [S], seq 1385041201, win 64240, options [mss 1460,sackOK,TS val 4013577595 ecr 0,nop,wscale 7], length 0
09:07:22.423999 eth0  In  IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [S.], seq 328463598, ack 1385041202, win 65436, options [mss 1160,sackOK,TS val 1622830836 ecr 4013577595,nop,wscale 7], length 0
09:07:22.424038 eth0  Out IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 1, win 502, options [nop,nop,TS val 4013577601 ecr 1622830836], length 0
09:07:22.424182 eth0  Out IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [P.], seq 1:33, ack 1, win 502, options [nop,nop,TS val 4013577602 ecr 1622830836], length 32
09:07:22.424238 eth0  Out IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [F.], seq 33, ack 1, win 502, options [nop,nop,TS val 4013577602 ecr 1622830836], length 0
09:07:22.427474 eth0  In  IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [.], ack 33, win 511, options [nop,nop,TS val 1622830838 ecr 4013577602], length 0
09:07:22.465180 eth0  In  IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [.], ack 34, win 511, options [nop,nop,TS val 1622830879 ecr 4013577602], length 0
09:07:22.511511 eth0  In  IP static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED> > static.125.10.167.89.clients.your-server.de.34766: Flags [F.], seq 1, ack 34, win 511, options [nop,nop,TS val 1622830925 ecr 4013577602], length 0
09:07:22.511541 eth0  Out IP static.125.10.167.89.clients.your-server.de.34766 > static.135.94.42.77.clients.your-server.de.<SYNC_PORT_REDACTED>: Flags [.], ack 2, win 502, options [nop,nop,TS val 4013577689 ecr 1622830925], length 0
```

# SmallChungus Serveer lOgs

```bash
[splitdo@hel-2 db_replication_sync]$ ./server
🔐 Database Replication Sync Server
===================================

🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
🖥️ Server Configuration:
   Local Server:  smallchungus.<DOMAIN_REDACTED> (<SMALL_CHUNGUS_IPv4_REDACTED>)
   HTTP Port:     <HTTP_PORT_REDACTED>
   Sync Port:     <SYNC_PORT_REDACTED>
   Remote Server: bigchungus.<DOMAIN_REDACTED> (<BIGCHUNGUS_IPv4_REDACTED>)

⚠️ Shared memory already exists - cleaning up old instance
✅ Shared memory destroyed
✅ Shared state initialized with default values
✅ Shared memory created successfully
✅ Shared state initialized with default values
🍴 Forking sync process...
✅ Sync process forked successfully (PID: 36590)
🚀 Starting main HTTP server process
🔄 Child process starting sync server
🚀 Starting sync process (PID: 36590)
🔄 SYNC: Initializing sync process with enhanced logging
🆕 SYNC: Version 2.0 - FIXED DATABASE CONTEXT BUG
🐛 SYNC: Debug mode: DISABLED
📝 SYNC: Verbose logging: ENABLED
🔒 SYNC PROCESS ISOLATION VERIFICATION:
   ├── Sync Process PID: 36590
   ├── Parent HTTP PID: 36583
   ├── Process Group ID: 36583
   ├── Session ID: 35254
   └── Own Address Space: ✅ Isolated (fork-based)
🌐 SYNC: Detecting server configuration...
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
🚀 Starting HTTP server process (PID: 36583)
   Server: smallchungus.<DOMAIN_REDACTED> (<SMALL_CHUNGUS_IPv4_REDACTED>)
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
✅ Items database initialized successfully (next_id: 1)
✅ HTTP server will signal sync process via shared memory
🚀 Items API server listening on port <HTTP_PORT_REDACTED> (SSL: Yes)
✅ HTTP server started successfully
🔄 Running HTTP server event loop...
✅ Server is now ready to accept connections on https://smallchungus.<REDACTED>
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
🖥️ Server Configuration:
   Local Server:  smallchungus.<DOMAIN_REDACTED> (<SMALL_CHUNGUS_IPv4_REDACTED>)
   HTTP Port:     <HTTP_PORT_REDACTED>
   Sync Port:     <SYNC_PORT_REDACTED>
   Remote Server: bigchungus.<DOMAIN_REDACTED> (<BIGCHUNGUS_IPv4_REDACTED>)

🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
🔧 Sync protocol initialized for SMALLCHUNGUS
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
🌐 Got IPv4 from curl -4 -s --max-time 5 ifconfig.me: <SMALL_CHUNGUS_IPv4_REDACTED>
🌐 Detected public IPv4: <SMALL_CHUNGUS_IPv4_REDACTED>
✅ Detected server type: SMALLCHUNGUS
📋 SYNC: Server configuration detected:
   Local Server:  smallchungus.<DOMAIN_REDACTED> (<SMALL_CHUNGUS_IPv4_REDACTED>)
   Remote Target: bigchungus.<DOMAIN_REDACTED> (<BIGCHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED>)
   Sync Port:     <SYNC_PORT_REDACTED>
🔧 SYNC: Target verified - sending to remote server's local IP
💾 SYNC: Initializing database context for sync process...
✅ Items database initialized successfully (next_id: 1)
✅ SYNC: Database context initialized successfully for sync process
👂 Starting sync server on 0.0.0.0:<SYNC_PORT_REDACTED> (all interfaces)
✅ Sync server listening on 0.0.0.0:<SYNC_PORT_REDACTED>
🔄 Running sync event loop (fire-and-forget mode)...
✅ Sync process is ready (no startup dependencies)
🔄 SYNC: Starting main event loop with TCP server and queue monitoring
📥 GET /api/v1/items
🔗 SYNC: Incoming connection from <BIGCHUNGUS_IPv4_REDACTED>:59434
📥 SYNC: Received valid message from <BIGCHUNGUS_IPv4_REDACTED>
🔍 SYNC RECEIVED MESSAGE DUMP:
   ├── Magic: 0xDEADBEEF (expected: 0xDEADBEEF)
   ├── Version: 1 (expected: 1)
   ├── Operation: C (CREATE)
   ├── Reserved: 0x0000
   ├── Item ID: 1
   ├── Name Length: 6
   ├── Name: 'test_1'
   ├── CRC32: 0x4A4F14BB
   └── Total Size: 32 bytes
📥 SYNC: Processing received message - op=C, id=1, name_len=6
🔍 SYNC: Message validation - magic=0xDEADBEEF, version=1, crc32=0x4A4F14BB
📊 SYNC: Message size: 32 bytes (expected: 32)
🔒 SYNC: Attempting non-blocking database access...
✅ SYNC: Database lock acquired for sync operation
🚀 SYNC: Starting fire-and-forget database operation...
🔄 SYNC: Fire-and-forget CREATE - id=1, name='test_1'
💾 SYNC: [VERSION 2.2] Executing REAL database write (MUTEX ALREADY HELD)
💾 SYNC: Starting database transaction (mutex already held)...
💾 SYNC: Writing item to database - ID=1, Name='test_1'
💾 SYNC: Updating next_id to 2
💾 SYNC: Committing database transaction...
✅ SYNC: Item successfully written to database: ID=1, Name='test_1'
💾 SYNC: [VERSION 2.2] Database write completed with result: 0
✅ SYNC: Fire-and-forget CREATE successful - item 1 'test_1'
🔓 SYNC: Releasing database lock for HTTP operations...
✅ SYNC: Database available for HTTP requests
✅ SYNC: Message processed successfully
📥 GET /api/v1/items
📥 POST /api/v1/items
✅ Item created: ID=2, Name='test_2'
🔄 SYNC: Queuing CREATE for item 2 ('test_2')
📋 Queued sync: op=C, id=2, name='test_2'
✅ SYNC: CREATE queued for sync process
📤 SYNC: Processing queued operation - op=C, id=2, name='test_2'
📊 SYNC: Message dequeued successfully from shared memory
🔧 SYNC: Creating CREATE message for item 2
📝 SYNC: CREATE message - id=2, name='test_2', name_len=6
✅ SYNC: Message created successfully (32 bytes, CRC32: 0x0ED1E272)
🔍 SYNC OUTGOING MESSAGE DUMP:
   ├── Magic: 0xDEADBEEF (expected: 0xDEADBEEF)
   ├── Version: 1 (expected: 1)
   ├── Operation: C (CREATE)
   ├── Reserved: 0x0000
   ├── Item ID: 2
   ├── Name Length: 6
   ├── Name: 'test_2'
   ├── CRC32: 0x0ED1E272
   └── Total Size: 32 bytes
📡 SYNC: Attempting to connect to <BIGCHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED>
🔄 SYNC: Connection attempt starting...
🔄 SYNC: Connection attempt 1/5 to <BIGCHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED>
🔗 SYNC: Connecting to <BIGCHUNGUS_IPv4_REDACTED>:<SYNC_PORT_REDACTED> (timeout: 5s)...
✅ SYNC: Connected successfully after 1 attempts
📤 SYNC: Sending message over TCP connection
✅ SYNC: Message sent successfully (32 bytes)
🔌 SYNC: Closing TCP connection
✅ SYNC: Message transmitted successfully to remote server
📋 SYNC: Message details - magic=0xDEADBEEF, version=1, op=C, id=2
✅ SYNC: Message processing complete (total processed: 1)
📥 GET /api/v1/items
📊 SYNC: Status - Loop iteration 1000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%
📊 SYNC: Status - Loop iteration 2000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%
📊 SYNC: Status - Loop iteration 3000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%
📊 SYNC: Status - Loop iteration 4000, Messages processed: 1
📊 COMPREHENSIVE SYNC STATISTICS:
   ┌─ Message Statistics
   ├── Messages Sent: 1
   ├── Messages Received: 1
   ├── Messages Failed: 0
   ├─ Connection Statistics
   ├── Connection Attempts: 1
   ├── Connection Failures: 0
   ├─ Database Statistics
   ├── DB Operations Success: 1
   ├── DB Operations Failed: 0
   └─ Success Rates
      ├── Connection Success: 100.00%
      └── Database Success: 100.00%

```
