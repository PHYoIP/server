# PHYoIP Server

> [!NOTE]
> [Work in Progress](#work-in-progress)

> [!WARNING]
> This server implementation is intended for LAN operation, do not expose it to public networks. See
> [Implementation Guide](https://github.com/PHYoIP/protocol/blob/main/doc/implementation.md).

If a serial port is specified, the server acts as a gateway server (= server with integrated gateway client).

Usage:
```
phyoip-server [PORT [SPCFG DEV BAUD [CONFIG]]]
phyoip-server --help
```

Examples:
```sh
phyoip-server # using the default port
phyoip-server 1234
phyoip-server 1234 A,0D0A /dev/ttyS4 115200
phyoip-server 0 B,1500 COM7 19200 # using the default port
phyoip-server 1234 A,0A,24 COM3 9600 8E2
```

### Serial Protocol Config (SPCFG)
Comma separated list of parameters. The first parameter specifies the protocol type.

#### `A` ASCII Protocol
ASCII protocols use one or two stop symbols, and optionally one start symbol: `A,STOP[,START]`. Only the stop symbol may have two characters. The start symbol can not be NULL.

|      Symbol      | Description                                     |
|:----------------:|:------------------------------------------------|
| `xx`,<br/>`xxxx` | `x` has to be a hexadecimal digit               |
|       `LF`       | Line Feed, 0A<sub>h</sub>, 10<sub>d</sub>       |
|       `CR`       | Carriage Return, 0D<sub>h</sub>, 13<sub>d</sub> |
|      `CRLF`      | `CR` and `LF`, 0D0A<sub>h</sub>                 |
|      `NULL`      | Null terminator, 00<sub>h</sub>, 0<sub>d</sub>  |

#### `B` Binary Protocol _(not yet implemented)_
`B,TO[,LEN]`
- `TO` timout as microseconds
- `LEN` byte offset of the length specifier of the message



## Work in Progress

Done:
- [x] TCP server, up to 20 client connections
- [x] CMP: register with ACK (and register timeout), delist, peer info request/reply
- [x] client permissions: multiple clients may write to egress, only one to ingress (the gateway client counts as one), client types which would create a feedback loop are denied
- [x] routing of UART packets according to the client permissions
- [x] gateway: serial port config (baud rate, data bits, parity, stop bits)
- [x] gateway: egress packets are written to the serial port
- [x] gateway: ingress packets with the ASCII protocol (`A`)
- [x] builds on Linux (CMake) and Windows (Visual Studio)

Open:
- [ ] gateway: binary protocol (`B`)
- [ ] discovery protocol (DISCOP)
- [ ] reject connections over the client limit gracefully on protocol level (currently the connection is just closed)
- [ ] dimension the gateway task's cycle time with respect to the [protocol timeout](#b-binary-protocol-not-yet-implemented)
