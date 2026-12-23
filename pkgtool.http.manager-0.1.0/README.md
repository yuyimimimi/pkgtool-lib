# pkgtool.http.manager

Unique named HTTP-server lifecycle manager.

The public header is lightweight:

```c
#include "http_server_manager.h"
```

It exposes a config-only `pkgtool_http_server_create`, name-keyed route/lifecycle
operations, pointer-stable outbound HTTP/1.1 transport slots and read-only
status snapshots. `struct http_server`, network connection records and all
server configuration setters are private to this package's source translation
unit.

The outbound slot ABI v1 transports raw cleartext HTTP bytes. It deliberately
does not serialize requests, parse responses or terminate TLS; those remain
higher protocol layers or future slot versions. Slots can be recycled without
invalidating their pointer until the owning named server is removed.

`pkgtool.http` publishes the complete server graph as a provider interface and
13 `kind=support` header-only ABI contracts for arguments, registration, status,
cookies, CORS, files, headers, multipart data, request control and extended
CONNECT registration. The manager has explicit `requires` edges to all 13
support contracts, the provider server root and `pkgtool.network` TCP capability.
None of those support objects has a process-global lifecycle, so the
application-facing capability root remains unique.
