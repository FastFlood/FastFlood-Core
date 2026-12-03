#!/usr/bin/env python3
"""
Wrapper directing to generate_hazard_diagrams.py to ensure the latest
hazard-specific scientific schematics are generated.
"""

from generate_hazard_diagrams import generate_all

if __name__ == "__main__":
    generate_all()
