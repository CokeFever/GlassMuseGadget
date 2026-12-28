#ifndef BTSTACK_CONFIG_H
#define BTSTACK_CONFIG_H

// Port related features
#define HAVE_ASSERT
#define HAVE_MALLOC
#define HAVE_POSIX_FILE_IO
#define HAVE_POSIX_TIME

// BTstack features (lean BLE Peripheral only for Google Glass BCM4330 BT 4.0)
#define ENABLE_BLE
#define ENABLE_LE_PERIPHERAL
#define ENABLE_LOG_ERROR
#define ENABLE_LOG_INFO
#define ENABLE_PRINTF_HEXDUMP
#define ENABLE_SOFTWARE_AES128

// Buffers and DB
#define HCI_ACL_PAYLOAD_SIZE 1024
#define HCI_INCOMING_PRE_BUFFER_SIZE 14
#define MAX_ATT_DB_SIZE 1024

#define NVM_NUM_LINK_KEYS 8
#define MAX_NR_LE_DEVICE_DB_ENTRIES 8

// Required for BTstack GATT server
#define ENABLE_ATT_DELAYED_RESPONSE

#endif
