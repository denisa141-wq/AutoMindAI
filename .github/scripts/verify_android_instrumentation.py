#!/usr/bin/env python3
"""Fail closed unless Android instrumentation produced valid, passing XML reports."""
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

report_dir = Path("app/build/outputs/androidTest-results/connected/debug")
reports = sorted(report_dir.rglob("*.xml")) if report_dir.exists() else []
if not reports:
    print(f"ERROR: no Android instrumentation XML reports found under {report_dir}")
    sys.exit(1)

total_tests = total_failures = total_errors = 0
try:
    for report in reports:
        root = ET.parse(report).getroot()
        tests = int(root.attrib.get("tests", "0"))
        failures = int(root.attrib.get("failures", "0"))
        errors = int(root.attrib.get("errors", "0"))
        total_tests += tests
        total_failures += failures
        total_errors += errors
        print(f"{report}: tests={tests}, failures={failures}, errors={errors}")
except (ET.ParseError, OSError, ValueError) as exc:
    print(f"ERROR: unable to validate instrumentation report: {exc}")
    sys.exit(1)

if total_tests < 1:
    print("ERROR: instrumentation produced no executed tests")
    sys.exit(1)
if total_failures or total_errors:
    print(f"ERROR: instrumentation failed: {total_failures} failures, {total_errors} errors")
    sys.exit(1)
print(f"Instrumentation result verified: {total_tests} tests, 0 failures, 0 errors")
