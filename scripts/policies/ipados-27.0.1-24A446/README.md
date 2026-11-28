Root policies for negroni (iPad17,3 / J820AP, iPadOS 27.0.1 24A446).

These are the verified policy headers qusno1/UniXNU-vermeer ships for the same restore image (its record: the same
files sheng uses): OS and SystemOS manifest.header.bin (544 bytes), trusted-key.bin (395 bytes) and
verification.json. The OS image digest 8a12cdad... / volume 2F8E6EED-68D5-4261-B8A3-12571BAA2DD4 and SystemOS
d5b4873d... / F914C62A-AD00-47C6-8281-5746291C339A match the UniXNU ipados-27.0.1-24A446 profile [root].

With CONFIG_XNU_SOURCE_STORAGE_TABLES="userdata" only these headers go into the boot image; the block tables are
rebuilt deterministically from the profile's disk images when the root image for the `ios` partition is made.
unixnu.root_policies.validate() accepts both (checked 2026-11-27).
