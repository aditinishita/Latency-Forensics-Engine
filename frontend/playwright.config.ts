import { defineConfig, devices } from '@playwright/test';

const baseURL = process.env.PLAYWRIGHT_BASE_URL ?? 'http://localhost:5173';
const fullMatrix = process.env.FULL_BROWSER_MATRIX === '1';

const defaultProjects = [
  {
    name: 'chromium-desktop',
    use: { ...devices['Desktop Chrome'], viewport: { width: 1440, height: 1000 } },
  },
  {
    name: 'chromium-mobile',
    use: { ...devices['Pixel 5'] },
  },
];

const matrixProjects = [
  {
    name: 'chrome-desktop',
    use: { ...devices['Desktop Chrome'], channel: 'chrome', viewport: { width: 1440, height: 1000 } },
  },
  {
    name: 'firefox-desktop',
    use: { ...devices['Desktop Firefox'], viewport: { width: 1440, height: 1000 } },
  },
  {
    name: 'edge-desktop',
    use: { ...devices['Desktop Edge'], channel: 'msedge', viewport: { width: 1440, height: 1000 } },
  },
  {
    name: 'chromium-mobile',
    use: { ...devices['Pixel 5'] },
  },
];

export default defineConfig({
  testDir: './tests/e2e',
  timeout: 90_000,
  expect: { timeout: 15_000 },
  fullyParallel: false,
  workers: 1,
  reporter: [
    ['list'],
    ['html', { open: 'never', outputFolder: 'playwright-report' }],
    ['json', { outputFile: 'test-results/browser-regression.json' }],
  ],
  use: {
    baseURL,
    trace: 'retain-on-failure',
    screenshot: 'only-on-failure',
    video: 'retain-on-failure',
  },
  projects: fullMatrix ? matrixProjects : defaultProjects,
});
