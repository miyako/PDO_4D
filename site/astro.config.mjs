import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

export default defineConfig({
  site: 'https://miyako.github.io',
  base: '/PDO_4D',
  trailingSlash: 'always',
  integrations: [
    starlight({
      title: 'PDO_4D',
      description: 'A PDO driver for the 4D SQL server. PHP 8.2 to 8.6 on macOS, Windows and Linux, ready to load.',
      favicon: '/favicon.svg',
      logo: { src: './public/favicon.svg', alt: '' },
      social: [{ icon: 'github', label: 'GitHub', href: 'https://github.com/miyako/PDO_4D' }],
      editLink: { baseUrl: 'https://github.com/miyako/PDO_4D/edit/main/site/' },
      customCss: ['./src/styles/theme.css'],
      components: { Hero: './src/components/Hero.astro' },
      expressiveCode: { themes: ['github-dark-default', 'github-light-default'], defaultProps: { wrap: true } },
      sidebar: [
        { label: 'Overview', link: '/' },
        { label: 'Install', slug: 'install' },
        { label: 'Connect', slug: 'connecting' },
        { label: 'Types and parameters', slug: 'types' },
        { label: "4D's SQL", slug: 'sql' },
        { label: 'Transactions', slug: 'transactions' },
        { label: 'Errors', slug: 'errors' },
        { label: 'Coming from 0.3', slug: 'migrating' },
      ],
    }),
  ],
});
