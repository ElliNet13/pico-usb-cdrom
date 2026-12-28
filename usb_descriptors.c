#include "tusb.h"
#include "status.h"
#include "modes.h"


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

    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,

    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0101,

    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,

    .bNumConfigurations = 0x01
};

uint8_t const* tud_descriptor_device_cb(void)
{
    if (mode == NORMAL) return (uint8_t const*) &desc_device;
    static tusb_desc_device_t single;
    single = desc_device;
    single.bDeviceClass = single.bDeviceSubClass = single.bDeviceProtocol = 0;
    single.bcdUSB = 0x0110;
    single.idProduct = mode == COMPAT ? 0x0122 : 0x0123;
    return (uint8_t const*) &single;
}

//--------------------------------------------------------------------+
// Configuration Descriptor
//--------------------------------------------------------------------+

enum
{
    ITF_NUM_MSC = 0,
    ITF_NUM_CDC,
    ITF_NUM_CDC_DATA,
    ITF_NUM_TOTAL
};

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN + TUD_CDC_DESC_LEN)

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
        64),
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 0, 0x83, 8, 0x04, 0x84, 64)
};

uint8_t const* tud_descriptor_configuration_cb(uint8_t index)
{
    static const uint8_t single[] = {
        TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN, 0, 100),
        TUD_MSC_DESCRIPTOR(0, 0, 0x81, 0x02, 64)
    };
    if (index) return NULL;
    return mode == NORMAL ? desc_configuration : single;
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

uint16_t lang[] = {0x0304, 0x0409};

USB_STR_DESC(manufacturer, "Home Ltd.");
USB_STR_DESC(product, "USB DVD-ROM");
USB_STR_DESC(drop_product, "Pico ISO Loader");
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
    if (index == 2 && mode == UPLOAD) return drop_product;
    // Include startup failures in the USB product string for headless diagnostics.
    if (index == 2 && !disc_sectors()) {
        static uint16_t desc[32];
        const char *prefix = "USB DVD-ROM ";
        const char *reason = disc_state();
        unsigned n = 1;
        while (*prefix) desc[n++] = *prefix++;
        while (*reason && n < TU_ARRAY_SIZE(desc)) desc[n++] = *reason++;
        desc[0] = 0x0300 | (2 * n);
        return desc;
    }
    return index < TU_ARRAY_SIZE(string_desc_arr) ? string_desc_arr[index] : NULL;
}
