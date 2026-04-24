import React from 'react';
import { BrowserRouter, Routes, Route, Link, useLocation } from 'react-router-dom';
import { Terminal, LogIn, FolderSearch } from 'lucide-react';
import ConsolePage from './pages/ConsolePage';
import LoginPage from './pages/LoginPage';
import ExplorerPage from './pages/ExplorerPage';

function Navbar() {
  const location = useLocation();
  const navItems = [
    { path: '/', label: 'Console', icon: Terminal },
    { path: '/login', label: 'Login', icon: LogIn },
    { path: '/explorer', label: 'Explorer', icon: FolderSearch }
  ];

  return (
    <nav style={{ padding: '20px', display: 'flex', gap: '20px', justifyContent: 'center' }}>
      {navItems.map(item => (
        <Link 
          key={item.path} 
          to={item.path}
          style={{
            display: 'flex',
            alignItems: 'center',
            gap: '8px',
            textDecoration: 'none',
            color: location.pathname === item.path ? 'var(--accent)' : 'var(--text-secondary)',
            fontWeight: location.pathname === item.path ? 600 : 400,
            transition: 'color 0.2s'
          }}
        >
          <item.icon size={18} />
          {item.label}
        </Link>
      ))}
    </nav>
  );
}

function App() {
  return (
    <BrowserRouter>
      <Navbar />
      <Routes>
        <Route path="/" element={<ConsolePage />} />
        <Route path="/login" element={<LoginPage />} />
        <Route path="/explorer" element={<ExplorerPage />} />
      </Routes>
    </BrowserRouter>
  );
}

export default App;
