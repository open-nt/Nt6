# YANG modules

The published YANG modules of the IETF, IANA and IEEE, for Nt Yang, Nt Netconf, Nt Restconf and Nt Tsn. They are here
to develop and test against: `nt_yang_tests` loads every one of them. No library, tool or package of Nt includes them.

The files are not under the MIT license of the rest of the repository; see [LICENSE](LICENSE). The IETF and IANA
modules have the Revised BSD License. The IEEE lets its modules be reproduced for their intended purpose, which is
**not** an open-source license: keep them unmodified.

| Folder | Modules | What |
|---|---|---|
| `ietf/` | 225 | The modules of the RFCs: interfaces, IP, system, hardware, alarms, NETCONF, RESTCONF, routing and so on |
| `iana/` | 22 | The registries of IANA: interface types, hardware classes, cryptographic algorithms |
| `ieee/` | 84 | IEEE 802, 802.1 (bridges, TSN, gPTP, FRER, LLDP, MACsec), 802.3 (Ethernet), 1588 (PTP), IEC/IEEE 60802 |

- Source: <https://github.com/YangModels/yang>, commit `2827d0dae8946b7e3248cd4fc1db63e672229215` (2026-12-20),
  downloaded on 2026-12-29, from `standard/ietf/RFC`, `standard/iana` and
  `standard/ieee/published/{802,802.1,802.3,1588,60802}`.
- Changes: none. Do not reformat the files; some have CRLF line endings or trailing spaces.
- Only the newest revision of each module is here. For an IANA module that is in both `standard/iana` and
  `standard/ietf/RFC`, that is the newer of the two.
- Left out: older revisions, drafts, examples (`example-*`, `ietf-foo`, `ietf-template`, `ietf-mud-detext-example`) and
  IEEE 1906.1 (nanoscale communication).

Every import resolves within the three folders, so give a context all of them:

```cpp
QYangContext yang;
for (const char *folder : {"ietf", "iana", "ieee"})
    yang.addSearchPath(QStringLiteral("third_party/yang/") + QLatin1String(folder));
yang.loadModule("ieee802-dot1q-sched-bridge");
```

A device may implement older revisions, or deviate from these. `QNetconfSchemaLoader` gets the modules of the device
itself.

To update, copy the same folders from a newer commit by the same rules, and change the commit, dates and counts above.
