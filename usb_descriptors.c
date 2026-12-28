#include "tusb.h"


#define USB_PID 0x0121
#define USB_VID 0x2209
#define USB_BCD 0x0200

//--------------------------------------------------------------------+
// Device Descriptor
//--------------------------------------------------------------------+

tusb_desc_device_t const desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = USB_BCD,

    .bDeviceClass       = 0x00,
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,

    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,

    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,

    .bNumConfigurations = 0x01
};

uint8_t const* tud_descriptor_device_cb(void)
{
    return (uint8_t const*) &desc_device;
}

//--------------------------------------------------------------------+
// Configuration Descriptor
//--------------------------------------------------------------------+

enum
{
    ITF_NUM_MSC = 0,
    ITF_NUM_TOTAL
};

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN)

uint8_t const desc_configuration[] =
{
    TUD_CONFIG_DESCRIPTOR(
        1,
        ITF_NUM_TOTAL,
        0,
        CONFIG_TOTAL_LEN,
        0,
        100),

    TUD_MSC_DESCRIPTOR(
        ITF_NUM_MSC,
        0,
        0x81,   // EP IN
        0x02,   // EP OUT
        64)
};

uint8_t const* tud_descriptor_configuration_cb(uint8_t index)
{
    (void) index;
    return desc_configuration;
}

//--------------------------------------------------------------------+
// String Descriptors
//--------------------------------------------------------------------+

#define USB_STR_DESC(name, val)                                     \
struct {                                                            \
    uint8_t len;                                                    \
    uint8_t type;                                                   \
    uint16_t arr[sizeof(u##val)/2 - 1];                             \
} _##name = {                                                       \
    .len  = sizeof(u##val),                                         \
    .type = 0x03,                                                   \
    .arr  = u##val                                                  \
};                                                                  \
uint16_t const* const name = (uint16_t*)&_##name

uint16_t lang[] = {4, 0x03, 0x0409};

USB_STR_DESC(manufacturer, "Home Ltd.");
USB_STR_DESC(product, "USB DVD-ROM");
USB_STR_DESC(serial, "12345678");

const uint16_t* string_desc_arr[] =
{
    lang,
    manufacturer,
    product,
    serial
};

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void) langid;
    return index < TU_ARRAY_SIZE(string_desc_arr) ? string_desc_arr[index] : NULL;
}
