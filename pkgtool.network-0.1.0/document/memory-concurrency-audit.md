# 内存与并发安全审计

本文件记录 `pkgtool.network` 的资源所有权、锁域、失败路径和并发风险审计证据。

## 范围

本审计只关心资源释放责任和共享状态同步，不分析运行期字段的业务语义或借用抽象。

输入来自当前 Pkgtool：

~~~text
package symbols --id pkgtool.network
package show --id pkgtool.network
graph package show --id pkgtool.network
~~~

Pkgtool 当前能稳定给出文件分类、结构体、函数体、初始化/析构、包含关系和子系统
单例策略；它尚未直接给出资源分配/释放与锁域语义。本文在 Pkgtool 符号结果上
投影内存和并发关系。

## 资源释放责任

| 资源 | 获取点 | 正常释放点 | 结论 |
|---|---|---|---|
| `thread_slot` | `thread_pool_init` 的 `calloc` | `thread_pool_release` 或初始化回滚 | 正常路径成对 |
| `pthread_t` | `thread_pool_init` 的 `pthread_create` | `thread_slot_release` / `thread_pool_release` 的 join | 失败返回被忽略，需修 |
| 连接槽 `connection_slot` | `connection_pool_register` 的 `calloc` | `connection_pool_release` | 正常路径成对 |
| socket fd | `socket` / `accept` 后交给连接或监听记录 | `connection_slot_release` / `listener_record_release` | close 失败后仍放弃 fd 所有权 |
| 接收缓冲区 | `network_add_connection` 的 `malloc` | `connection_record_release` 的 `free` | 正常和大部分回滚路径成对 |
| 连接记录 | `network_add_connection` 的 `calloc` | `network_close_connection` 摘链后 `free` | 依赖 worker 已停止 |
| 监听记录 | `network_register_listener` 的 `calloc` | `network_close_listener` 摘链后 `free` | 依赖 worker 已停止 |

## 锁域

| 共享状态 | 锁 |
|---|---|
| 连接/监听链表、计数、running、回调计数、IO 用户计数 | `network.mutex` |
| 线程池状态、槽位链表、任务描述和任务状态 | `thread_pool.mutex` |
| 连接池状态、连接槽链表和连接状态 | `connection_pool.mutex` |

观察到的嵌套顺序是：

~~~text
network.mutex -> thread_pool.mutex
~~~

worker 执行任务前释放 `thread_pool.mutex`，用户事件回调也在释放
`network.mutex` 后执行，因此当前正常路径没有发现反向锁顺序或回调持锁执行。
Pkgtool 导出的静态调用图共 224 个唯一函数、471 条边、0 个非平凡 SCC。

## 发现

### P1：线程池初始化回滚存在数据竞争

`thread_pool_init` 的部分线程启动失败后，在未持有 `thread_pool.mutex` 的情况下
修改线程池状态和槽位 `retire_requested`，随后发送条件变量通知。worker 在锁内
读取同一字段，构成数据竞争，并可能丢失唤醒，最终阻塞在 join。

### P1：join 失败后仍销毁并释放线程对象

`thread_slot_release` 和 `thread_pool_release` 忽略 `pthread_join` 返回值，
之后仍销毁条件变量、清空或释放槽位。若线程没有真正结束，会造成悬空访问和并发
资源破坏。

### P1：关闭失败后仍释放连接/监听记录

`network_close_connection` 在 `connection_pool_close` 失败后仍继续摘链并释放记录；
`network_close_listener` 忽略 request_stop、wait、recycle 的结果后继续释放监听记录。
如果 worker 未停止，释放记录会使 worker 持有悬空指针。

### P2：READY 槽位在关闭回滚中可能无法归还

`connection_pool_close` 对 READY 槽位执行 request_stop 后使其进入
STOP_REQUESTED；`thread_pool_recycle` 拒绝回收该状态，可能导致 leased_count
永久不归零，后续 `thread_pool_release` 失败。

### P2：close 失败仍放弃 fd 所有权

连接槽和监听记录在 `close` 返回失败后仍把 fd 设置为 -1。Linux 的常见路径通常
已经释放 fd，但该写法不能从代码层证明所有失败情况都不泄漏。

### P2：包级 release 丢失错误

公开 `pkgtool_network_release` 返回 void；内部 `network_subsystem_release`
在 `network_release` 失败时直接返回，公开层无法报告部分清理失败。

## 结论

正常路径的资源获取和释放基本清晰，锁域也基本分离；当前真正需要补强的是失败路径。
Pkgtool 的价值不是替人读业务字段，而是把“分配点、释放点、线程创建点、join 点、
锁获取顺序和回调边界”变成可计算关系，持续证明没有泄漏、重复释放、悬空访问和
锁顺序反转。

## 修复结果

| 原问题 | 当前处理 |
|---|---|
| 线程池初始化失败回滚无锁 | 回滚状态和 retire 标志现在在同一把线程池互斥锁下修改 |
| join 失败后继续销毁/释放 | join 或条件变量取消失败立即返回，不再释放仍可能被 worker 引用的槽位 |
| 连接关闭失败后释放记录 | worker 停止失败时保留连接记录；仅完成资源回收后摘链并释放 |
| 监听关闭失败后释放记录 | worker 停止失败时保留监听记录，避免 accept worker 悬空访问 |
| READY 槽位无法 recycle | READY 槽位现在直接转为 FINISHED，可被安全回收 |
| close 失败仍静默丢弃错误 | 内部 close 返回 -2，表示资源已回收但 socket close 系统调用失败 |
| void release 隐藏部分清理 | 内部保留返回状态；公开 ABI 的 void 限制仍保留 |

最终门禁：

~~~text
MSVC C11 source/test syntax: PASS
clang-format --dry-run --Werror: PASS
clang-tidy clang-analyzer-*: PASS
subsystems:check: 17 packages PASS
package validation: valid=true, policyValid=true, violations=0, warnings=0
backend tests: 197 / 197 PASS
generated layout: 19 / 19 PASS
WSL runtime: BLOCKED by Wsl/E_ACCESS_DENIED
~~~

Linux 真实 `pthread/socket` 运行和 ThreadSanitizer/AddressSanitizer 尚未执行，不能把
Windows 语法检查冒充为并发运行证明。

## 2026-11-13 WSL 真实运行补验

WSL 权限开放后，Ubuntu 24.04 / Linux 6.18 / GCC 13.3.0 已完成真实构建和
`pthread/socket` smoke：

~~~text
CMake configure/build: PASS
ctest pkgtool_network_smoke: PASS
normal smoke repeated 100 times: PASS
ASan + UBSan + LeakSanitizer repeated 20 times: PASS
TSan with `setarch x86_64 -R` repeated 20 times: PASS
~~~

首轮真实 smoke 发现 `network_send` 可能在 `network_connect` 返回后、接收 worker
切换 `active` 之前失败。连接记录现在在发布 token 前即标记为可发送，消除了首个
数据包的启动竞态。该测试在修复前失败于 `network_smoke.c:345`，修复后稳定通过。

默认地址布局下 TSan 报 `unexpected memory mapping`，属于 WSL/Linux 地址空间与
TSan 的运行环境冲突；使用 `setarch x86_64 -R` 关闭 ASLR 后 TSan 正常运行并
通过。该项必须连同启动条件一起记录，不能省略命令而声称“裸跑通过”。

## 2026-11-14 TCP server reactor concurrency audit

Accepted connection 的 socket 和 write FIFO 由 reactor 线程与 control thread
共同访问，但所有权边界固定：

```text
network mutex protects:
  reactor attachment and epoll interest
  write FIFO head/tail
  queued byte count
  deadline
  io_users

reactor thread alone performs:
  recv
  send for queued blocks
  epoll_wait and event dispatch

control thread performs:
  epoll detach request
  shutdown
  wait for io_users == 0
  discard write FIFO
  close socket and free record
```

Critical close ordering:

```text
set closing
-> epoll DEL
-> shutdown
-> wait callback io_users
-> drop write FIFO
-> close slot
-> unlink and free connection
```

写 FIFO 不能使用同一 `io_users` 计数，否则 close 等待队列用户释放时会与“等待后
再丢弃队列”形成互等。因此 write block 不计入 `io_users`；当前 reactor event
作为唯一正在调用 send 的用户持有 `io_users`，close 等它退出后再安全释放队列。

另一个实测竞态是 accept 顺序：如果先注册 EPOLLIN 再执行 EVENT_ACCEPTED，
reactor 可能先交付 DATA，而 HTTP exchange 尚未创建。当前顺序固定为：

```text
publish connection
-> EVENT_ACCEPTED
-> EPOLLIN registration
```

验证：

```text
network smoke PASS
accepted worker_slot NULL PASS
internal server worker leases = listener only
HTTP 96 simultaneous loopback requests PASS
HTTP keep-alive idle timeout PASS
ASan + UBSan + LSan network/http PASS
TSan(setarch x86_64 -R) network/http PASS
```

尚未解决：单 reactor 慢 handler 阻塞、多 reactor sharding、大文件 continuation。
Listener 与 accepted connection 已进入同一 epoll reactor，不能把这些剩余限制
隐藏在“epoll implemented”的结论下。
