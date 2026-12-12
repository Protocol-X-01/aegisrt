#!/usr/bin/env python3
"""
Results Visualization for AegisRT Performance Testing
"""

import json
import matplotlib.pyplot as plt
import numpy as np
from typing import Dict, Any

def load_results(filename: str) -> Dict[Any, Any]:
    """Load JSON results file"""
    try:
        with open(filename, 'r') as f:
            return json.load(f)
    except FileNotFoundError:
        print(f"Results file {filename} not found")
        return {}
    except json.JSONDecodeError as e:
        print(f"Error parsing {filename}: {e}")
        return {}

def plot_single_point_performance(results: Dict[Any, Any]):
    """Plot single point performance results"""
    if not results or "single_point_tests" not in results:
        print("No single point test data available")
        return
    
    measurements = results["single_point_tests"]["measurements"]
    
    if not measurements:
        print("No measurements found in single point test data")
        return
    
    # Extract data for plotting
    grid_sizes = [f"{m['grid_size'][0]}x{m['grid_size'][1]}" for m in measurements]
    baseline_times = [m['baseline_time'] * 1000 for m in measurements]  # Convert to ms
    optimized_times = [m['optimized_time'] * 1000 for m in measurements]  # Convert to ms
    speedups = [m['speedup'] for m in measurements]
    
    # Create figure with subplots
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(15, 6))
    
    # Plot execution times
    x = np.arange(len(grid_sizes))
    width = 0.35
    
    ax1.bar(x - width/2, baseline_times, width, label='Baseline (Linear)', alpha=0.8)
    ax1.bar(x + width/2, optimized_times, width, label='Optimized (Quantum)', alpha=0.8)
    
    ax1.set_xlabel('Grid Size')
    ax1.set_ylabel('Execution Time (ms)')
    ax1.set_title('Single Point Search Performance')
    ax1.set_xticks(x)
    ax1.set_xticklabels(grid_sizes)
    ax1.legend()
    ax1.grid(True, alpha=0.3)
    
    # Plot speedups
    ax2.bar(grid_sizes, speedups, color='green', alpha=0.7)
    ax2.set_xlabel('Grid Size')
    ax2.set_ylabel('Speedup Factor')
    ax2.set_title('Performance Speedup')
    ax2.grid(True, alpha=0.3)
    
    # Add value labels on bars
    for i, v in enumerate(speedups):
        ax2.text(i, v + 0.05, f'{v:.2f}x', ha='center', va='bottom')
    
    plt.tight_layout()
    plt.savefig('/home/protocolx/Projects/aegisrt/testing/single_point_performance.png', dpi=300, bbox_inches='tight')
    plt.close()
    
    print("✓ Single point performance chart saved as single_point_performance.png")

def plot_multi_target_scalability(results: Dict[Any, Any]):
    """Plot multi-target scalability results"""
    if not results or "scalability_tests" not in results:
        print("No scalability test data available")
        return
    
    measurements = results["scalability_tests"]["measurements"]
    
    if not measurements:
        print("No measurements found in scalability test data")
        return
    
    # Extract data for plotting
    target_counts = [m['target_count'] for m in measurements]
    sequential_times = [m['sequential_time'] * 1000 for m in measurements]  # Convert to ms
    parallel_times = [m['parallel_time'] * 1000 for m in measurements]  # Convert to ms
    speedups = [m['speedup'] for m in measurements]
    
    # Create figure with subplots
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(15, 6))
    
    # Plot execution times
    ax1.plot(target_counts, sequential_times, 'o-', label='Sequential', linewidth=2, markersize=6)
    ax1.plot(target_counts, parallel_times, 's-', label='Parallel', linewidth=2, markersize=6)
    
    ax1.set_xlabel('Number of Targets')
    ax1.set_ylabel('Execution Time (ms)')
    ax1.set_title('Multi-Target Processing Scalability')
    ax1.legend()
    ax1.grid(True, alpha=0.3)
    
    # Plot speedups
    ax2.plot(target_counts, speedups, 'o-', color='red', linewidth=2, markersize=6)
    ax2.set_xlabel('Number of Targets')
    ax2.set_ylabel('Speedup Factor')
    ax2.set_title('Parallel Processing Speedup')
    ax2.grid(True, alpha=0.3)
    
    # Add value labels on points
    for i, (count, speedup) in enumerate(zip(target_counts, speedups)):
        ax2.annotate(f'{speedup:.2f}x', (count, speedup), textcoords="offset points", 
                    xytext=(0,10), ha='center')
    
    plt.tight_layout()
    plt.savefig('/home/protocolx/Projects/aegisrt/testing/multi_target_scalability.png', dpi=300, bbox_inches='tight')
    plt.close()
    
    print("✓ Multi-target scalability chart saved as multi_target_scalability.png")

def plot_tracking_performance(results: Dict[Any, Any]):
    """Plot moving target tracking performance"""
    if not results or "method_comparison" not in results:
        print("No tracking method comparison data available")
        return
    
    methods_data = results["method_comparison"]["methods"]
    
    if not methods_data:
        print("No method comparison data found")
        return
    
    # Extract data for plotting
    methods = [m['tracking_method'].title() for m in methods_data]
    avg_times = [m['average_tracking_time'] * 1000 for m in methods_data]  # Convert to ms
    speedups = [m.get('speedup', 1.0) for m in methods_data]
    accuracies = [m['accuracy'] * 100 for m in methods_data]  # Convert to percentage
    
    # Create figure with subplots
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(15, 6))
    
    # Plot average tracking times
    bars1 = ax1.bar(methods, avg_times, color=['blue', 'green', 'orange'], alpha=0.7)
    ax1.set_xlabel('Tracking Method')
    ax1.set_ylabel('Average Time per Position (ms)')
    ax1.set_title('Moving Target Tracking Performance')
    ax1.grid(True, alpha=0.3)
    
    # Add value labels on bars
    for bar, time_val in zip(bars1, avg_times):
        ax1.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.05,
                f'{time_val:.2f}ms', ha='center', va='bottom')
    
    # Plot speedups and accuracies
    x = np.arange(len(methods))
    width = 0.35
    
    bars2 = ax2.bar(x - width/2, speedups, width, label='Speedup', alpha=0.7, color='green')
    ax2_twin = ax2.twinx()
    bars3 = ax2_twin.bar(x + width/2, accuracies, width, label='Accuracy', alpha=0.7, color='blue')
    
    ax2.set_xlabel('Tracking Method')
    ax2.set_ylabel('Speedup Factor')
    ax2_twin.set_ylabel('Accuracy (%)')
    ax2.set_title('Tracking Method Comparison')
    ax2.set_xticks(x)
    ax2.set_xticklabels(methods)
    ax2.legend([bars2, bars3], ['Speedup', 'Accuracy'])
    ax2.grid(True, alpha=0.3)
    
    # Add value labels
    for bar, speedup in zip(bars2, speedups):
        ax2.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.05,
                f'{speedup:.2f}x', ha='center', va='bottom')
    
    for bar, accuracy in zip(bars3, accuracies):
        ax2_twin.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 1,
                     f'{accuracy:.1f}%', ha='center', va='bottom')
    
    plt.tight_layout()
    plt.savefig('/home/protocolx/Projects/aegisrt/testing/tracking_performance.png', dpi=300, bbox_inches='tight')
    plt.close()
    
    print("✓ Moving target tracking chart saved as tracking_performance.png")

def generate_text_summary(results: Dict[Any, Any]) -> str:
    """Generate a text summary of the results"""
    summary = []
    summary.append("AEGISRT PERFORMANCE TESTING RESULTS SUMMARY")
    summary.append("=" * 50)
    
    # Single point performance summary
    if "single_point_tests" in results:
        measurements = results["single_point_tests"]["measurements"]
        if measurements:
            summary.append("\nSINGLE POINT SEARCH PERFORMANCE:")
            for m in measurements:
                summary.append(f"  {m['grid_size'][0]}x{m['grid_size'][1]} grid: {m['speedup']:.2f}x speedup")
    
    # Multi-target scalability summary
    if "scalability_tests" in results:
        measurements = results["scalability_tests"]["measurements"]
        if measurements:
            summary.append("\nMULTI-TARGET PROCESSING:")
            last_measurement = measurements[-1]  # Get results for highest target count
            summary.append(f"  {last_measurement['target_count']} targets: {last_measurement['speedup']:.2f}x speedup")
    
    # Tracking performance summary
    if "method_comparison" in results:
        methods = results["method_comparison"]["methods"]
        if methods:
            summary.append("\nMOVING TARGET TRACKING:")
            for method in methods:
                speedup = method.get('speedup', 1.0)
                accuracy = method['accuracy']
                summary.append(f"  {method['tracking_method'].title()}: {speedup:.2f}x speedup, {accuracy*100:.1f}% accuracy")
    
    return "\n".join(summary)

def main():
    """Main function to visualize all results"""
    print("GENERATING PERFORMANCE TEST VISUALIZATIONS")
    print("=" * 50)
    
    # Load compiled results
    results = load_results('/home/protocolx/Projects/aegisrt/testing/final_compiled_results.json')
    
    if not results or "phases" not in results:
        print("No compiled results found. Run the tests first.")
        return
    
    # Extract individual phase results
    phase1_results = results["phases"].get("Phase 1: Single Point Performance", {})
    phase2_results = results["phases"].get("Phase 2: Multi-Target Scenarios", {})
    phase3_results = results["phases"].get("Phase 3: Moving Target Tracking", {})
    
    # Generate visualizations
    try:
        plot_single_point_performance(phase1_results)
    except Exception as e:
        print(f"Warning: Could not generate single point performance chart: {e}")
    
    try:
        plot_multi_target_scalability(phase2_results)
    except Exception as e:
        print(f"Warning: Could not generate multi-target scalability chart: {e}")
    
    try:
        plot_tracking_performance(phase3_results)
    except Exception as e:
        print(f"Warning: Could not generate tracking performance chart: {e}")
    
    # Generate text summary
    try:
        text_summary = generate_text_summary({
            "single_point_tests": phase1_results,
            "scalability_tests": phase2_results,
            "method_comparison": phase3_results
        })
        
        with open('/home/protocolx/Projects/aegisrt/testing/results_summary.txt', 'w') as f:
            f.write(text_summary)
        print("\n✓ Text summary saved as results_summary.txt")
        print("\n" + text_summary)
        
    except Exception as e:
        print(f"Warning: Could not generate text summary: {e}")
    
    print("\nVISUALIZATION COMPLETE")

if __name__ == "__main__":
    main()