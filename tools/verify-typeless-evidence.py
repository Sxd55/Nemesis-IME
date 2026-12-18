#!/usr/bin/env python3
"""Read-only checks of source-bound Typeless evidence and isolated prototype deps.

Only the JSON report is written. No shipped code or DLL is loaded or executed;
no learning table is read. Matching hashes prove local byte correspondence,
not runtime behavior, service-side claims, or a cryptographic attestation by REA.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
from datetime import datetime, timezone
from functools import lru_cache


ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "artifacts" / "typeless-20261023"
PROTOTYPE = ROOT / "proposals" / "voice-assistant"
EXPECTED_INSTALLER = "1eb7b899fadca4efb29bdf6b614617722c86f9360fbc336f6684d432993086da"
EXPECTED_ASAR = "cc27ad70c460c47a1f5c206ac5d1baa575e10ec01c4aca1ffd43ba3dd46b17f3"
EXPECTED_NATIVE = "9974a10dfbf4747af46b2d9e5ac2cc25ea021946d714512df65b99ebd8ff243b"


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def sha(data):
    return hashlib.sha256(data).hexdigest()


def file_sha(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(4 * 1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def safe_path(base, relative):
    # This validator accepts manifests as data, never as shell commands or code.
    path = (base / relative.replace("\\", "/")).resolve()
    if not path.is_relative_to(base.resolve()):
        raise ValueError("Manifest path escapes its intended directory")
    return path


@lru_cache(maxsize=12)
def utf16_bytes(text):
    return text.encode("utf-16-le", errors="surrogatepass")


def js_slice(text, start, end):
    encoded = utf16_bytes(text)
    if not (0 <= start <= end <= len(encoded) // 2):
        raise ValueError("Invalid JavaScript UTF-16 range")
    return encoded[2 * start : 2 * end].decode("utf-16-le", errors="surrogatepass")


def source_position(position, replacements, end=False):
    delta = 0
    for row in replacements:
        if position < row["derivedStart"]:
            break
        if position < row["derivedEnd"]:
            return row["sourceEnd"] if end else row["sourceStart"]
        delta += (row["derivedEnd"] - row["derivedStart"]) - (row["sourceEnd"] - row["sourceStart"])
    return position - delta


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ART / "evidence-validation.json")
    args = parser.parse_args()
    groups = []
    current = None

    def group(name):
        nonlocal current
        current = {"name": name, "checks": 0, "failures": [], "details": {}}
        groups.append(current)

    def check(condition, message):
        current["checks"] += 1
        if not condition:
            current["failures"].append(message)

    def check_file(path, expected_hash, expected_bytes=None):
        check(path.is_file(), f"Missing file: {path}")
        if not path.is_file():
            return
        check(file_sha(path) == expected_hash, f"SHA256 mismatch: {path}")
        if expected_bytes is not None:
            check(path.stat().st_size == expected_bytes, f"Size mismatch: {path}")

    try:
        group("original-artifact-identity")
        check_file(ROOT.parent / "Typeless-2.8.3-x64-Setup.exe", EXPECTED_INSTALLER, 156446088)
        asar_path = ART / "extracted/resources/app.asar"
        check_file(asar_path, EXPECTED_ASAR, 307005561)
        native_path = ART / "extracted/resources/lib/input-helper/build/windows/x64/InputHelper.dll"
        check_file(native_path, EXPECTED_NATIVE)

        group("asar-header-and-94-extracted-text-members")
        with asar_path.open("rb") as stream:
            prefix = stream.read(16)
            header_size = struct.unpack_from("<I", prefix, 4)[0]
            json_size = struct.unpack_from("<I", prefix, 12)[0]
            tree = json.loads(stream.read(json_size))
            data_start = 8 + header_size
            members = {}

            def walk(node, parent=""):
                for name, item in node.get("files", {}).items():
                    relative = parent + "/" + name if parent else name
                    if "files" in item:
                        walk(item, relative)
                    else:
                        members[relative] = item

            walk(tree)
            inventory = read_json(ART / "asar-inventory.json")
            check(inventory["headerSize"] == header_size, "ASAR inventory header size mismatch")
            check(inventory["jsonLength"] == json_size, "ASAR inventory JSON length mismatch")
            check(len(members) == len(inventory["files"]) == 11176, "ASAR inventory member count mismatch")
            inv = {row["path"]: row for row in inventory["files"]}
            check(set(inv) == set(members), "ASAR inventory member names differ")
            for name, item in members.items():
                row = inv.get(name, {})
                check(row.get("size") == item.get("size") and row.get("offset") == item.get("offset")
                      and row.get("unpacked", False) == item.get("unpacked", False),
                      f"ASAR inventory metadata mismatch: {name}")
            manifest = read_json(ART / "source-manifest.json")
            sources = {row["path"]: row for row in manifest["files"]}
            check(len(sources) == len(manifest["files"]) == 94, "Extracted text manifest must have 94 unique members")
            source_bytes = {}
            for name, row in sources.items():
                item = members.get(name)
                check(item is not None, f"Manifest member missing from ASAR header: {name}")
                if item is None:
                    continue
                offset = data_start + int(item["offset"])
                stream.seek(offset)
                original = stream.read(item["size"])
                source_bytes[name] = original
                extracted_path = safe_path(ART / "sources", name)
                check(offset == row["asarOffset"], f"ASAR absolute offset mismatch: {name}")
                check(len(original) == row["bytes"] == item["size"], f"ASAR member byte count mismatch: {name}")
                check(sha(original) == row["sha256"], f"ASAR member digest mismatch: {name}")
                check(extracted_path.read_bytes() == original, f"Extracted source does not equal original ASAR bytes: {name}")
                integrity = item.get("integrity")
                if integrity:
                    check(integrity.get("algorithm") == "SHA256" and integrity["hash"] == sha(original),
                          f"ASAR recorded integrity mismatch: {name}")
            current["details"] = {"inventoryMembers": len(members), "textMembers": len(sources),
                                  "textBytes": sum(x["bytes"] for x in sources.values()),
                                  "coordinateConvention": "zero-based half-open; ASAR offsets are absolute bytes"}

        group("static-substitution-map-reconstruction")
        maps = {}
        derived_texts = {}
        summary = read_json(ART / "derived-static/decode-summary.json")
        check(len(summary) == 5, "Expected five independently mapped derived JavaScript files")
        replacement_count = 0
        for summary_row in summary:
            member = summary_row["path"]
            derived_path = safe_path(ART, summary_row["derivedPath"])
            mapping = read_json(Path(str(derived_path) + ".map.json"))
            maps[member] = mapping
            original = source_bytes[member].decode("utf-8")
            derived = derived_path.read_text(encoding="utf-8")
            derived_texts[member] = derived
            check(mapping["member"] == member, f"Substitution member mismatch: {member}")
            check(mapping["sourceSha256"] == summary_row["sourceSha256"] == sha(source_bytes[member]),
                  f"Substitution source digest mismatch: {member}")
            check(mapping["sourceBytes"] == len(source_bytes[member]), f"Substitution source byte count mismatch: {member}")
            check(mapping["sourceUTF16"] == len(utf16_bytes(original)) // 2,
                  f"Substitution source UTF16 count mismatch: {member}")
            replacements = mapping["replacements"]
            check(len(replacements) == summary_row["replacements"], f"Substitution count mismatch: {member}")
            last = 0
            chunks = []
            derived_cursor = 0
            for row in replacements:
                a, b = row["sourceStart"], row["sourceEnd"]
                check(a >= last and b > a, f"Invalid/overlapping substitution source range: {member}:{a}")
                unchanged = js_slice(original, last, a)
                chunks.extend([unchanged, row["text"]])
                derived_cursor += len(utf16_bytes(unchanged)) // 2
                check(row["derivedStart"] == derived_cursor, f"Substitution derived start mismatch: {member}:{a}")
                derived_cursor += len(utf16_bytes(row["text"])) // 2
                check(row["derivedEnd"] == derived_cursor, f"Substitution derived end mismatch: {member}:{a}")
                check(json.loads(row["text"]) == row["value"], f"Substitution JSON literal mismatch: {member}:{a}")
                last = b
            chunks.append(js_slice(original, last, len(utf16_bytes(original)) // 2))
            check("".join(chunks) == derived, f"Derived file cannot be reconstructed from original + map: {member}")
            replacement_count += len(replacements)
        current["details"] = {"derivedMembers": len(summary), "substitutions": replacement_count,
                              "limitation": "Reconstructs exact recorded transformations; does not independently prove the decoder's semantic correctness."}

        group("36-source-bound-evidence-excerpts")
        excerpts = read_json(ART / "source-excerpts.json")
        check(excerpts == read_json(ART / "static-evidence.json"), "Source-excerpts and static-evidence copies differ")
        check(excerpts["parentArtifact"]["sha256"] == EXPECTED_ASAR, "Excerpt parent artifact mismatch")
        rows = excerpts["records"]
        check([x["id"] for x in rows] == [f"JS{i:02}" for i in range(1, 37)], "Expected ordered unique local evidence labels JS01-JS36")
        for row in rows:
            name = row["member"]
            original_bytes = source_bytes[name]
            original = original_bytes.decode("utf-8")
            start, end = row["sourceUTF16Range"]
            a, b = row["sourceByteRange"]
            source_excerpt = js_slice(original, start, end)
            check(row["sourceSha256"] == sha(original_bytes), f"{row['id']}: source SHA mismatch")
            check(source_excerpt == row["originalExcerpt"], f"{row['id']}: original UTF16 excerpt mismatch")
            check(a == len(js_slice(original, 0, start).encode("utf-8")) and b == len(js_slice(original, 0, end).encode("utf-8")),
                  f"{row['id']}: UTF16 to UTF8 coordinate mismatch")
            check(original_bytes[a:b] == row["originalExcerpt"].encode("utf-8"), f"{row['id']}: original byte excerpt mismatch")
            check(row["asarAbsoluteByteRange"] == [sources[name]["asarOffset"] + a, sources[name]["asarOffset"] + b],
                  f"{row['id']}: absolute ASAR range mismatch")
            check(sha(row["excerpt"].encode("utf-8")) == row["excerptSha256"], f"{row['id']}: displayed excerpt SHA mismatch")
            if "derivedFile" in row:
                da, db = row["derivedUTF16Range"]
                check(safe_path(ART, row["derivedFile"]) == safe_path(ART / "derived-static", name),
                      f"{row['id']}: derived file path mismatch")
                check(safe_path(ART, row["substitutionMap"]) == Path(str(safe_path(ART / "derived-static", name)) + ".map.json"),
                      f"{row['id']}: substitution map path mismatch")
                check(js_slice(derived_texts[name], da, db) == row["excerpt"], f"{row['id']}: derived excerpt mismatch")
                check([source_position(da, maps[name]["replacements"]), source_position(db, maps[name]["replacements"], True)] == [start, end],
                      f"{row['id']}: reverse mapping to original range mismatch")
            else:
                check(row["excerpt"] == source_excerpt, f"{row['id']}: original display excerpt mismatch")
        current["details"] = {"excerpts": len(rows), "derivedExcerpts": sum("derivedFile" in x for x in rows),
                              "rawExcerptDigests": {x["id"]: sha(x["originalExcerpt"].encode("utf-8")) for x in rows},
                              "labels": "JSxx are supplemental local labels, not REA server Evidence IDs"}

        group("native-REA-records-and-export-consistency")
        expected = {
            "input-helper-insert-evidence.json": ("ev_c0c7b1b3ee818279958421890046b7948638f8d3a0f44b4d77292321f4ec56cf", "0x18000f520"),
            "input-helper-paste-evidence.json": ("ev_f0acb678d8427f34c2ea1bb7f082366c3de905ce56279841406775e58fe38ec4", "0x18000bc80"),
        }
        native_records = {}
        for filename, (evidence_id, address) in expected.items():
            row = read_json(ART / filename)
            native_records[evidence_id] = row
            check(row["evidence_id"] == evidence_id, f"Native Evidence ID mismatch: {filename}")
            check(row["subject"]["digest"]["sha256"] == EXPECTED_NATIVE, f"Native subject digest mismatch: {filename}")
            check(row["subject"]["architecture"] == "x86_64", f"Native architecture mismatch: {filename}")
            check(row["provider"]["id"] == "ghidra" and row["provider"]["version"] == "12.1.4", f"Native provider mismatch: {filename}")
            check(row["operation"] == "procedure_pseudo_code" and row["parameters"]["procedure"] == address,
                  f"Native procedure identity mismatch: {filename}")
            check(row["raw_result"]["value"] == row["normalized_result"], f"Native raw/normalized text mismatch: {filename}")
        paste = native_records[expected["input-helper-paste-evidence.json"][0]]["normalized_result"]
        check("SendInput(4,&local_b8,0x28)" in paste and "UVar1 == 4" in paste, "Paste pseudo-code must retain SendInput event-count result")
        check("0x11" in paste and "0x56" in paste, "Paste pseudo-code lacks observed Ctrl/V key values")
        full = read_json(ART / "rea-complete-evidence.json")
        full_records = {row["evidence_id"]: row for row in full["records"]}
        for evidence_id, row in native_records.items():
            check(full_records.get(evidence_id) == row, f"Standalone native Evidence differs from full export: {evidence_id}")
        check(len(full_records) == len(full["records"]) == 14, "Full REA export must have 14 unique records")
        original_summary = full_records.get("ev_0f2240b61c703a25d7e34a7579d89676d89fe9d9fbfcf313cb6999797b45ae2a", {})
        original_coverage = original_summary.get("normalized_result", {}).get("summary", {}).get("coverage", {})
        check(original_coverage.get("application", {}).get("status") == "partial", "Original JS application graph coverage must remain partial")
        check(original_coverage.get("semantic", {}).get("status") == "partial" and original_coverage.get("semantic", {}).get("truncated") is True,
              "Original JS semantic graph coverage must remain partial/truncated")
        current["details"] = {"fullExportRecords": len(full_records), "nativeEvidenceIds": list(native_records),
                              "limitation": "ID/subject/export correspondence checked locally; no independent REA signature authentication. SendInput count is not document commit evidence."}

        group("derived-REA-coverage-and-identity")
        derived_summary = read_json(ART / "rea-derived-summary.json")
        check(derived_summary["evidence_id"] == "ev_51243b267fb471024f15d554213d7db691331532e1302ef2d196924e6910ed4f", "Derived summary Evidence ID mismatch")
        normalized = derived_summary["normalized_result"]
        coverage = normalized["summary"]["coverage"]
        check(coverage["application"]["status"] == "partial", "Derived application graph must remain partial")
        check(coverage["semantic"]["status"] == "partial" and coverage["semantic"]["truncated"] is True,
              "Derived semantic graph must remain partial/truncated")
        check(normalized["coverage"]["status"] == "complete-within-view", "Summary view coverage changed")
        check(normalized["summary"]["statistics"]["parsed_javascript_files"] == 5, "Derived selected source count mismatch")
        derived_export = read_json(ART / "rea-derived-evidence.json")
        records = {row["evidence_id"]: row for row in derived_export["records"]}
        check(len(records) == len(derived_export["records"]) == 3, "Derived export must have three unique records")
        check(records.get(derived_summary["evidence_id"]) == derived_summary, "Derived summary differs from export")
        parent = records.get(normalized["parent_evidence_id"], {})
        check(parent.get("evidence_id") == "ev_3c4b4fe478933348f02b035ec2e0b1cb969123abf8b3dfc8f80835f455e630bd", "Derived parent Evidence missing")
        check(parent.get("subject", {}).get("digest", {}).get("sha256") == "2878d47c44a5374073682b53cd93a2072453ff72a4941108f3bf3a41e6a224d8", "Derived artifact recorded digest mismatch")
        current["details"] = {"application": coverage["application"], "semanticStatus": coverage["semantic"]["status"],
                              "semanticTruncated": coverage["semantic"]["truncated"],
                              "semanticUnknowns": coverage["semantic_unknowns"],
                              "limitation": "complete-within-view refers only to the bounded summary view; it does not make the parent application or semantic graph complete."}

        group("formal-source-and-installed-baseline")
        baseline = read_json(ART / "ime-baseline.json")
        installed_base = Path(os.environ.get("LOCALAPPDATA", str(Path.home() / "AppData/Local"))) / "MMfreeIME"
        check(len(baseline["source"]) == 12 and len(baseline["installed"]) == 5, "Unexpected baseline file counts")
        for category, base in (("source", ROOT), ("installed", installed_base)):
            for row in baseline[category]:
                check_file(safe_path(base, row["path"]), row["sha256"])
        current["details"] = {"sourceFiles": len(baseline["source"]), "installedFiles": len(baseline["installed"]),
                              "limitation": baseline["note"] + " Equality proves no change since that captured baseline, not since the start of the entire chat."}

        group("isolated-prototype-dependency-manifests")
        file_count = 0
        cache_count = 0
        for filename in ("dependency-manifest.json", "local-polish-dependencies.json"):
            manifest = read_json(PROTOTYPE / filename)
            for row in manifest["files"]:
                check_file(safe_path(PROTOTYPE, row["path"]), row["sha256"], row["bytes"])
                file_count += 1
            for row in manifest["downloads"]:
                cache = safe_path(ART / "downloads", row["name"])
                if cache.exists():
                    check_file(cache, row["sha256"], row["size"])
                    cache_count += 1
        current["details"] = {"manifestFileEntries": file_count, "availableDownloadCacheEntries": cache_count,
                              "limitation": "Checksum agreement validates dependency byte identity, not model quality or application behavior."}
    except Exception as exc:
        if current is None:
            group("validator-error")
        check(False, f"{type(exc).__name__}: {exc}")

    for item in groups:
        item["passed"] = not item["failures"]
    result = {
        "format": "typeless-evidence-validation/v1",
        "generatedAtUTC": datetime.now(timezone.utc).isoformat(),
        "workspace": str(ROOT),
        "method": "Read-only file/hash/header/coordinate/export-correspondence checks; no target execution or learning-table access.",
        "passed": all(item["passed"] for item in groups) and len(groups) == 8,
        "checks": sum(item["checks"] for item in groups),
        "groups": groups,
        "limits": [
            "Matching hashes establish local byte correspondence, not runtime reachability, quality, privacy enforcement or service-side behavior.",
            "The recorded string-substitution map is reconstructed exactly; its semantic decoder is not independently reimplemented here.",
            "REA Evidence IDs are matched to saved exports; this is not an independent digital-signature validation by the REA service.",
            "Only captured baseline files are compared; real user learning tables are never opened.",
        ],
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"passed": result["passed"], "checks": result["checks"], "groups": len(groups),
                      "failures": [x for group_ in groups for x in group_["failures"]], "report": str(args.output)}, ensure_ascii=False))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
