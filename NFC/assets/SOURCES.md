# NFC asset provenance

`mf_ultralight_c_dict.nfc` contains public MIFARE Ultralight C research and
default keys copied from Momentum Firmware:

- Project: https://github.com/Next-Flip/Momentum-Firmware
- Source: `applications/main/nfc/resources/nfc/assets/mf_ultralight_c_dict.nfc`
- Commit: `d3f89dfe2ef6b01839201598e9be1590cba80322`
- License: GNU General Public License v3.0

The archive installs only the dictionary at `NFC/system/`. Site-specific or
user-provisioned keys belong in `mf_ultralight_c_dict_user.nfc` and are not
bundled.

`skylanders.nfc` is the public figure ID/name resource from the same project:

- Source: `applications/main/nfc/resources/nfc/assets/skylanders.nfc`
- Commit: `d3f89dfe2ef6b01839201598e9be1590cba80322`
- License: GNU General Public License v3.0
- Installed read-only lookup path: `NFC/assets/skylanders.nfc`

`sz_id.nfc`, `sk_id.nfc`, and `sev_id.nfc` are public station ID/name resources
from the same project and commit, under GPLv3. They are installed read-only at
the corresponding paths under `NFC/assets/`.

`charlie_gates.nfc`, `charlie_types.nfc`, `clipper_agencies.nfc`, and
`clipper_zones.nfc` are generated from Momentum's public supported-card tables
at the same commit, under GPLv3.

`aic_tables.bin` contains the S-PAD substitution and access-code lookup tables
from `applications/main/nfc/plugins/supported_cards/aic.c` at the same commit,
under GPLv3. `scripts/gen_aic_tables.py` validates and extracts the three arrays
into the 7,404-byte binary installed at `NFC/assets/aic_tables.bin`.
