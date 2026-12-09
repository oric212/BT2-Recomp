import unittest

from smoke_package import problems


class ProblemsTest(unittest.TestCase):
    def test_faults_found(self):
        log = 'Game patch: widescreen\nCrash: access violation at bt2-game.exe+0x1234\nStopped: no Vulkan device\n'
        self.assertEqual(len(problems(log)), 2)

    def test_clean_log(self):
        log = ('Audio device: 2400 fields played\nHD textures: 0 files refused\nThe run ended without an error\n'
               '[INFO]: Found layer: VK_LAYER_LUNARG_crash_diagnostic.\n')
        self.assertEqual(problems(log), [])

    def test_case_ignored(self):
        self.assertEqual(problems('ERROR: the disc image is not SLUS-21441'), ['ERROR: the disc image is not SLUS-21441'])


if __name__ == '__main__':
    unittest.main()
