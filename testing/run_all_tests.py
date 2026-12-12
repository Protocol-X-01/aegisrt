#!/usr/bin/env python3
"""
Main Test Runner for AegisRT Performance Testing
"""

import subprocess
import sys
import json
import time
from typing import Dict, Any

def run_phase(phase_number: int, script_name: str, description: str) -> bool:
    """Run a specific test phase"""
    print(f"\n{'='*60}")
    print(f"RUNNING PHASE {phase_number}: {description}")
    print('='*60)
    
    try:
        # Run the test script
        result = subprocess.run([
            sys.executable, 
            f'/home/protocolx/Projects/aegisrt/testing/{script_name}.py'
        ], check=True, capture_output=True, text=True)
        
        print(result.stdout)
        if result.stderr:
            print("STDERR:", result.stderr)
            
        print(f"✓ Phase {phase_number} completed successfully")
        return True
        
    except subprocess.CalledProcessError as e:
        print(f"✗ Phase {phase_number} failed with return code {e.returncode}")
        print("STDOUT:", e.stdout)
        print("STDERR:", e.stderr)
        return False
    except FileNotFoundError:
        print(f"✗ Script {script_name}.py not found")
        return False

def compile_results() -> Dict[str, Any]:
    """Compile results from all test phases"""
    print("\nCompiling final results...")
    
    compiled_results = {
        "test_suite": "AegisRT Performance Testing",
        "phases": {},
        "summary": {},
        "timestamp": time.time()
    }
    
    # Try to load results from each phase
    result_files = [
        ("single_point_performance_results.json", "Phase 1: Single Point Performance"),
        ("multi_target_scenario_results.json", "Phase 2: Multi-Target Scenarios"),
        ("moving_target_tracking_results.json", "Phase 3: Moving Target Tracking")
    ]
    
    for filename, phase_name in result_files:
        try:
            with open(f'/home/protocolx/Projects/aegisrt/testing/{filename}', 'r') as f:
                compiled_results["phases"][phase_name] = json.load(f)
            print(f"✓ Loaded results from {filename}")
        except FileNotFoundError:
            print(f"⚠ Warning: {filename} not found")
            compiled_results["phases"][phase_name] = {"status": "missing"}
        except json.JSONDecodeError as e:
            print(f"✗ Error parsing {filename}: {e}")
            compiled_results["phases"][phase_name] = {"status": "corrupted", "error": str(e)}
    
    return compiled_results

def generate_final_summary(compiled_results: Dict[str, Any]) -> str:
    """Generate a final summary of all test results"""
    summary = []
    summary.append("AEGISRT PERFORMANCE TESTING SUMMARY")
    summary.append("=" * 50)
    summary.append(f"Test Suite Completed: {time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(compiled_results['timestamp']))}")
    summary.append("")
    
    # Summarize each phase
    for phase_name, phase_data in compiled_results["phases"].items():
        summary.append(f"{phase_name}:")
        if "status" in phase_data:
            summary.append(f"  Status: {phase_data['status']}")
        else:
            summary.append(f"  Status: Completed")
        summary.append("")
    
    # Add key metrics if available
    phase1 = compiled_results["phases"].get("Phase 1: Single Point Performance")
    if isinstance(phase1, dict) and "android_comparison" in phase1:
        android_comp = phase1["android_comparison"]
        if "measurements" in android_comp:
            summary.append("KEY PERFORMANCE METRICS:")
            for measurement in android_comp["measurements"]:
                summary.append(f"  {measurement['test_case']}: {measurement['speedup']:.2f}x speedup")
            summary.append("")
    
    summary.append("TESTING COMPLETE - Ready for analysis and deployment")
    
    return "\n".join(summary)

def main():
    """Main function to run all test phases"""
    print("AEGISRT COMPREHENSIVE PERFORMANCE TESTING")
    print("========================================")
    
    # Create testing directory if it doesn't exist
    import os
    os.makedirs('/home/protocolx/Projects/aegisrt/testing', exist_ok=True)
    
    # Run all three phases
    phases = [
        (1, "performance_test_framework", "Single Point Performance Tests"),
        (2, "multi_target_test", "Multi-Target Scenario Tests"),
        (3, "moving_target_test", "Moving Target Tracking Tests")
    ]
    
    results = []
    for phase_num, script_name, description in phases:
        success = run_phase(phase_num, script_name, description)
        results.append((phase_num, success))
        
        # Brief pause between phases
        if success and phase_num < len(phases):
            time.sleep(2)
    
    # Check if all phases completed successfully
    all_success = all(success for _, success in results)
    
    if all_success:
        print("\n" + "="*60)
        print("ALL TEST PHASES COMPLETED SUCCESSFULLY")
        print("="*60)
        
        # Compile and display results
        compiled_results = compile_results()
        final_summary = generate_final_summary(compiled_results)
        print(final_summary)
        
        # Save compiled results
        try:
            with open('/home/protocolx/Projects/aegisrt/testing/final_compiled_results.json', 'w') as f:
                json.dump(compiled_results, f, indent=2)
            print("\n✓ Final compiled results saved to final_compiled_results.json")
        except Exception as e:
            print(f"\n✗ Error saving compiled results: {e}")
        
        # Save summary
        try:
            with open('/home/protocolx/Projects/aegisrt/testing/final_summary.txt', 'w') as f:
                f.write(final_summary)
            print("✓ Final summary saved to final_summary.txt")
        except Exception as e:
            print(f"✗ Error saving summary: {e}")
            
    else:
        print("\n" + "="*60)
        print("SOME TEST PHASES FAILED")
        print("="*60)
        for phase_num, success in results:
            status = "PASSED" if success else "FAILED"
            print(f"Phase {phase_num}: {status}")
        
        return 1
    
    return 0

if __name__ == "__main__":
    sys.exit(main())