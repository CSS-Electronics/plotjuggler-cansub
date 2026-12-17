# CANedge / CANsub CSV Loader

Opens raw CAN CSV files from CSS Electronics' CAN devices in PlotJuggler 4 and decodes them to timeseries with a DBC:

- **CANedge**: log files converted with [mdf2csv](https://canlogger.csselectronics.com/canedge-getting-started/ce3/log-file-tools/mdf4-converters/)
- **CANsub**: traces saved in webCAN or recorded with python-can-cansub

Needs PlotJuggler 4.2.2 or later, which asks which loader to use when several open the same file type.

## Use

1. Open (or drop) the CSV and pick **CANedge / CANsub CSV Loader**. Other CSV files: pick PlotJuggler's own **CSV Loader**.
2. Select a channel and choose its DBC and protocol (Raw CAN, J1939 or NMEA 2000). The choice is remembered.

## Features

- **DBC decoding** per channel: topics `CAN/ch{N}/{message}`, named as by the CANsub stream, MF4 and BLF loaders. J1939
  and NMEA 2000 (incl. fast packets) are matched by PGN, one topic per source address.
- **Raw frames**: IDs the DBC does not decode can be plotted as bytes, `CAN/ch{N}/0x{id}`.
- **CAN FD**: payloads up to 64 bytes.
- **Remote frames and malformed rows** are skipped and counted in the import summary.

## File format

A header row naming the columns, then one frame per row. `;` or `,` separates the columns, and they are found by name:

```
TimestampEpoch;BusChannel;ID;IDE;DLC;DataLength;Dir;EDL;BRS;ESI;RTR;DataBytes
1788804336.940616;1;110;0;8;8;0;0;0;0;0;01005C15DA12B97C
```

`TimestampEpoch` (seconds, UTC), `BusChannel`, `ID` (hex) and `DataBytes` (hex) are required. Without `IDE`, an ID above
7FF counts as 29-bit.
