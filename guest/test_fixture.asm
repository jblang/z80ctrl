; Shared by the BDOS and CP/NET guest tests.  Verify the monitor mapped
; the disposable directory before using the suite's normal test filenames.
; marker_open and marker_close access the drive through the interface under test.
; Returns Z for the expected mapping or NZ with the failing status in A.
check_fixture:
        call    fixture_empty
        ret     nz
        ld      hl, p_marker
        ld      a, FA_WRITE + FA_CREATE_NEW ; Refuse an existing marker even after the empty-directory check
        call    z8c_fat_open
        ret     nz
        ld      a, b
        call    z8c_fat_close
        jr      nz, unlink_marker
        call    marker_open             ; Open the native FAT marker through the drive being tested
        call    z, marker_close
unlink_marker:
        push    af                      ; Save the guest open/close result while unlinking by FAT path
        ld      hl, p_marker
        call    z8c_fat_unlink
        pop     bc                      ; Recover the saved A in B, keeping the unlink flags
        ret     nz                      ; Report the unlink error first
        ld      a, b
        or      a
        ret     nz
        ; An identically named file on another drive would still open.
        call    marker_open
        jp      nz, check_marker_status
        call    marker_close
        ld      a, 0e1h                 ; marker still visible on this drive
        or      a
        ret

; Before creating the marker, insist on an empty, monitor-prepared directory.
fixture_empty:
        ld      hl, p_dir
        ld      de, fixture_buf
        call    z8c_fat_opendir
        ret     nz
        ld      a, b
        push    af                      ; Save the native directory handle across the read
        ld      hl, fixture_buf
        call    z8c_fat_readdir
        pop     bc
        push    af
        ld      a, b
        call    z8c_fat_closdir
        pop     bc                      ; Recover the read status in B, keeping the close flags
        ret     nz
        ld      a, b
        or      a
        ret     nz
        ld      a, (fixture_buf + 9)    ; first byte of the directory entry name
        or      a
        ret     z
        ld      a, 0e0h                 ; E0h identifies an occupied scratch directory
        ret
