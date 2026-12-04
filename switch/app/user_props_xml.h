/* user_props_xml: read and edit single properties of the game's Config/userProps.xml text.
 *
 * Purpose: the same tolerant matching as android/host/sims2_settings.c (xml_property_value,
 * xml_value, xml_set): find the first key="NAME", then the next '>', then atoi; set replaces that
 * element or inserts a new line before </cGZPropertySetString>. Not an XML parser; it exists to
 * stay byte-compatible with what the game writes.
 * Limits: names up to 63 bytes, one inserted line up to 255 bytes. Failure: false, text unchanged.
 */
#ifndef SWITCH_APP_USER_PROPS_XML_H
#define SWITCH_APP_USER_PROPS_XML_H

#include <stdbool.h>
#include <stddef.h>

#define USER_PROPS_ELEMENT_UINT32 "AnyUint32"
#define USER_PROPS_TYPE_UINT32 "0xeb61e4f7"
#define USER_PROPS_ELEMENT_STRING "AnyString"
#define USER_PROPS_TYPE_STRING "0x0b8bea18"
#define USER_PROPS_OPEN_TAG "<cGZPropertySetString"
#define USER_PROPS_CLOSE_TAG "</cGZPropertySetString>"

/* Value of property `name` as atoi would read it, or -1 when the property is absent. */
int user_props_int(const char *text, const char *name);

/* Set or add one property in place. `capacity` is the size of the buffer holding `text`
 * (including its NUL). False when the element is damaged, the closing tag is missing, or it will not fit. */
bool user_props_set(char *text, size_t capacity, const char *element, const char *type, const char *name,
                    const char *value);

#endif
