import json,shlex,subprocess
entries=json.load(open('rmcs_ws/build/rmcs_core/compile_commands.json'))
args=shlex.split(next(e['command'] for e in entries if e['file'].endswith('deformable-infantry-omni-b.cpp')))
args=args[:args.index('-o')]
subprocess.run(args+['-UNDEBUG','-O0','remote_integration.cpp','-L/opt/ros/jazzy/lib','-lrclcpp','-lrcutils','-o','remote_test'],check=True)
subprocess.run(['./remote_test'],check=True)
