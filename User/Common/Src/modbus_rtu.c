#include "modbus_rtu.h"
#include "port.h"
#include "mb.h"
#include "mbconfig.h"
#include "mbfunc.h"
#include <string.h>

static uint16_t holding[4] = {0, 0, 0, 1};
static uint16_t telemetry[10];

void Modbus_SetAddress(uint8_t address)
{
    if (address >= 1 && address <= 247) holding[3] = address;
}

void Modbus_SetTelemetry(const uint16_t values[10])
{
    for (unsigned index = 0; index < 10; index++) telemetry[index] = values[index];
}

static uint16_t Word(const uint8_t *bytes)
{
    return ((uint16_t)bytes[0] << 8) | bytes[1];
}

static uint16_t Crc(const uint8_t *bytes, size_t count)
{
    uint16_t crc = 0xFFFF;
    while (count--)
    {
        crc ^= *bytes++;
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1U) ? 0xA001U : 0U);
    }
    return crc;
}

eMBException prveMBError2Exception(eMBErrorCode status)
{
    if (status == MB_ENOREG) return MB_EX_ILLEGAL_DATA_ADDRESS;
    if (status == MB_EINVAL) return MB_EX_ILLEGAL_DATA_VALUE;
    return MB_EX_SLAVE_DEVICE_FAILURE;
}

eMBErrorCode eMBRegHoldingCB(UCHAR *data, USHORT address, USHORT count, eMBRegisterMode mode)
{
    if (address == 0 || !count) return MB_ENOREG;
    unsigned start = address - 1U;
    if (start + count > 14U || (mode == MB_REG_WRITE && (start == 0 || start + count > 4U)))
        return MB_ENOREG;
    if (mode == MB_REG_WRITE && start + count == 4U)
    {
        uint16_t device = Word(data + 2U * (3U - start));
        if (!device || device > 247U) return MB_EINVAL;
    }
    for (unsigned index = start; index < start + count; ++index, data += 2)
    {
        if (mode == MB_REG_WRITE) holding[index] = Word(data);
        else
        {
            uint16_t value = index < 4U ? holding[index] : telemetry[index - 4U];
            data[0] = value >> 8;
            data[1] = value & 255U;
        }
    }
    return MB_ENOERR;
}

size_t Modbus_Reply(const uint8_t *request, size_t size, uint8_t reply[32], uint16_t voltage)
{
    if (size < 4 || request[0] != holding[3] || Crc(request, size) != 0) return 0;
    reply[0] = request[0];
    uint8_t function = reply[1] = request[1];
    size_t length = 2;
    unsigned error = 0;
    if (function != 3 && function != 6 && function != 16) error = 1;
    else if (size < 8 || (function != 16 && size != 8)) error = 3;
    else
    {
        unsigned start = Word(request + 2);
        unsigned count = function == 6 ? 1U : Word(request + 4);
        if (!count || count > (function == 16 ? 123U : 125U)) error = 3;
        else if (function == 16 && (size != 9U + count * 2U || request[6] != count * 2U)) error = 3;
        else if (start + count > 14 || (function != 3 && (start == 0 || start + count > 4))) error = 2;
        else if (function == 3 && count > 13U) error = 3;
        else
        {
            USHORT pdu_size = size - 3U;
            holding[0] = voltage;
            memcpy(reply + 1, request + 1, pdu_size);
            if (function == 3) error = eMBFuncReadHoldingRegister(reply + 1, &pdu_size);
            else if (function == 6) error = eMBFuncWriteHoldingRegister(reply + 1, &pdu_size);
            else error = eMBFuncWriteMultipleHoldingRegister(reply + 1, &pdu_size);
            if (!error) length = 1U + pdu_size;
        }
    }
    if (error)
    {
        reply[1] |= 0x80;
        reply[length++] = error;
    }
    uint16_t crc = Crc(reply, length);
    reply[length++] = crc & 255U;
    reply[length++] = crc >> 8;
    return length;
}
