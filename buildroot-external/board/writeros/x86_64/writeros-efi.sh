#!/bin/sh

writeros_valid_guid()
{
    printf '%s\n' "$1" | grep -Eiq '^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$'
}

writeros_efi_entries()
{
    awk -v guid="$1" -v active="${2:-any}" '
        {
            line = tolower($0)
            if (line ~ /^boot[0-9a-f][0-9a-f][0-9a-f][0-9a-f]\*?[[:space:]]+writeros[[:space:]]/ &&
                index(line, "hd(1,gpt," tolower(guid) ",")) {
                path = line
                sub(/^.*hd\(1,gpt,[^)]*\)\//, "", path)
                sub(/[[:space:]]+$/, "", path)
                if ((path == "\\efi\\boot\\bootx64.efi" || path == "file(\\efi\\boot\\bootx64.efi)") &&
                    (active == "any" || substr(line, 9, 1) == "*"))
                    print toupper(substr(line, 5, 4))
            }
        }
    '
}

writeros_efi_order()
{
    awk -F '[:,]' '
        /^BootOrder:/ {
            separator = ""
            for (i = 2; i <= NF; ++i) {
                field = toupper($i)
                gsub(/[[:space:]]/, "", field)
                if (field ~ /^[0-9A-F][0-9A-F][0-9A-F][0-9A-F]$/) {
                    printf "%s%s", separator, field
                    separator = ","
                }
            }
            exit
        }
    '
}

# Reuse the entry for the installed ESP and remove duplicates for that exact path.
writeros_register_efi()
{
    local disk="$1" guid="$2" listing entries entry chosen= order action=Reused final
    writeros_valid_guid "$guid" || return 1
    listing=$(efibootmgr -v) || return 1
    entries=$(printf '%s\n' "$listing" | writeros_efi_entries "$guid")
    if [ -z "$entries" ]; then
        action=Created
        efibootmgr --create --disk "$disk" --part 1 --label WriterOS --loader '\EFI\BOOT\BOOTX64.EFI' || return 1
        listing=$(efibootmgr -v) || return 1
        entries=$(printf '%s\n' "$listing" | writeros_efi_entries "$guid")
    fi
    order=$(printf '%s\n' "$listing" | writeros_efi_order)
    # Keep the first matching entry in firmware boot order when possible.
    for entry in $(printf '%s\n' "$order" | tr ',' ' ') $entries; do
        if printf '%s\n' "$entries" | grep -Fqx "$entry"; then
            chosen=$entry
            break
        fi
    done
    [ -n "$chosen" ] || return 1
    if ! printf '%s\n' "$listing" | writeros_efi_entries "$guid" active | grep -Fqx "$chosen"; then
        efibootmgr --bootnum "$chosen" --active || return 1
    fi
    case ",$order," in
        *",$chosen,"*) ;;
        *) efibootmgr --bootorder "$chosen${order:+,$order}" || return 1 ;;
    esac
    # Verify a usable entry before removing any duplicate.
    listing=$(efibootmgr -v) || return 1
    printf '%s\n' "$listing" | writeros_efi_entries "$guid" active | grep -Fqx "$chosen" || return 1
    order=$(printf '%s\n' "$listing" | writeros_efi_order)
    case ",$order," in *",$chosen,"*) ;; *) return 1 ;; esac
    for entry in $entries; do
        if [ "$entry" != "$chosen" ]; then
            efibootmgr --bootnum "$entry" --delete-bootnum || return 1
        fi
    done
    final=$(efibootmgr -v) || return 1
    [ "$(printf '%s\n' "$final" | writeros_efi_entries "$guid")" = "$chosen" ] || return 1
    printf '%s WriterOS UEFI entry Boot%s.\n' "$action" "$chosen"
}
