Bring-up dummy root policies for negroni (iPad17,3 / J820AP, iPadOS 27.0.1 24A446; formerly cupid's iPhone17,2 set).

The build-sheng-source-storage.py policy lookup is keyed by the OS build id
(`scripts/policies/*24A446`), and the assembled tree already contains UniXNU's
own `ipados-27.0.1-24A446` directory (prelink data), so this device directory
uses the same name to replace that directory's policy inputs instead of
adding a second `*24A446` match, which the builder refuses.

The 544-byte manifests carry the iPadOS 27.0.1 OS/SystemOS image digests (from the UniXNU ipados-27.0.1-24A446 profile [root]), at offset 56, and a
placeholder 395-byte anchor. They exist only to pass the builder's digest,
volume-UUID and key checks. The cupid kernel forces NATIVE_VERIFIED_BLOCK=0
and SourceRootPolicies returns true, so these signatures are never read.
