import React, { useState, useEffect } from 'react';
import { Image, RefreshCw, Download, FileText, ExternalLink } from 'lucide-react';

const ReportsPage = () => {
  const [reports, setReports] = useState([]);
  const [loading, setLoading] = useState(true);
  const [selectedReport, setSelectedReport] = useState(null);

  const fetchReports = async () => {
    setLoading(true);
    try {
      const response = await fetch('http://localhost:8080/api/reports');
      const data = await response.json();
      setReports(data);
    } catch (error) {
      console.error('Error fetching reports:', error);
    } finally {
      setLoading(false);
    }
  };

  useEffect(() => {
    fetchReports();
  }, []);

  return (
    <div style={{ padding: '20px', maxWidth: '1200px', margin: '0 auto' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '30px' }}>
        <div>
          <h1 style={{ margin: 0, fontSize: '2rem', color: 'var(--text-primary)' }}>Visualizador de Reportes</h1>
          <p style={{ color: 'var(--text-secondary)', marginTop: '5px' }}>
            Reportes Graphviz generados por el sistema (MBR, Inodos, Bloques, etc.)
          </p>
        </div>
        <button 
          onClick={fetchReports}
          style={{
            display: 'flex',
            alignItems: 'center',
            gap: '8px',
            padding: '10px 20px',
            backgroundColor: 'var(--bg-secondary)',
            border: '1px solid var(--border-color)',
            borderRadius: '8px',
            color: 'var(--text-primary)',
            cursor: 'pointer',
            transition: 'all 0.2s'
          }}
        >
          <RefreshCw size={18} className={loading ? 'animate-spin' : ''} />
          Refrescar
        </button>
      </div>

      {loading && reports.length === 0 ? (
        <div style={{ textAlign: 'center', padding: '100px' }}>
          <RefreshCw className="animate-spin" size={48} color="var(--accent)" />
          <p style={{ marginTop: '20px' }}>Cargando reportes...</p>
        </div>
      ) : reports.length === 0 ? (
        <div style={{ 
          textAlign: 'center', 
          padding: '100px', 
          backgroundColor: 'var(--bg-secondary)', 
          borderRadius: '16px',
          border: '2px dashed var(--border-color)'
        }}>
          <FileText size={64} color="var(--text-secondary)" style={{ opacity: 0.5 }} />
          <h3 style={{ marginTop: '20px', color: 'var(--text-secondary)' }}>No hay reportes generados aún</h3>
          <p style={{ maxWidth: '400px', margin: '10px auto', color: 'var(--text-secondary)', opacity: 0.8 }}>
            Ejecuta el comando <code>rep</code> en la consola para generar visualizaciones del sistema de archivos.
          </p>
        </div>
      ) : (
        <div style={{ 
          display: 'grid', 
          gridTemplateColumns: 'repeat(auto-fill, minmax(300px, 1fr))', 
          gap: '20px' 
        }}>
          {reports.map((report) => (
            <div 
              key={report.name}
              onClick={() => setSelectedReport(report)}
              style={{
                backgroundColor: 'var(--bg-secondary)',
                borderRadius: '12px',
                overflow: 'hidden',
                border: '1px solid var(--border-color)',
                cursor: 'pointer',
                transition: 'transform 0.2s, border-color 0.2s',
                ':hover': { transform: 'translateY(-4px)', borderColor: 'var(--accent)' }
              }}
            >
              <div style={{ 
                height: '200px', 
                backgroundColor: '#fff', 
                display: 'flex', 
                alignItems: 'center', 
                justifyContent: 'center',
                overflow: 'hidden',
                borderBottom: '1px solid var(--border-color)'
              }}>
                <img 
                  src={`http://localhost:8080/api/view_report/${report.name}`} 
                  alt={report.name}
                  style={{ maxWidth: '100%', maxHeight: '100%', objectFit: 'contain' }}
                />
              </div>
              <div style={{ padding: '15px' }}>
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'flex-start' }}>
                  <h4 style={{ margin: 0, fontSize: '1rem', color: 'var(--text-primary)', wordBreak: 'break-all' }}>
                    {report.name}
                  </h4>
                  <Image size={16} color="var(--accent)" />
                </div>
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginTop: '10px' }}>
                  <span style={{ fontSize: '0.8rem', color: 'var(--text-secondary)' }}>
                    {(report.size / 1024).toFixed(1)} KB
                  </span>
                  <div style={{ display: 'flex', gap: '10px' }}>
                    <a 
                      href={`http://localhost:8080/api/view_report/${report.name}`} 
                      target="_blank" 
                      rel="noopener noreferrer"
                      onClick={(e) => e.stopPropagation()}
                      style={{ color: 'var(--text-secondary)' }}
                    >
                      <ExternalLink size={16} />
                    </a>
                  </div>
                </div>
              </div>
            </div>
          ))}
        </div>
      )}

      {/* Modal para ver reporte en grande */}
      {selectedReport && (
        <div 
          style={{
            position: 'fixed',
            top: 0,
            left: 0,
            right: 0,
            bottom: 0,
            backgroundColor: 'rgba(0,0,0,0.85)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            zIndex: 1000,
            padding: '40px'
          }}
          onClick={() => setSelectedReport(null)}
        >
          <div 
            style={{ 
              maxWidth: '95%', 
              maxHeight: '95%', 
              backgroundColor: '#fff', 
              borderRadius: '12px',
              padding: '20px',
              position: 'relative'
            }}
            onClick={(e) => e.stopPropagation()}
          >
            <div style={{ display: 'flex', justifyContent: 'space-between', marginBottom: '15px' }}>
              <h3 style={{ margin: 0, color: '#333' }}>{selectedReport.name}</h3>
              <button 
                onClick={() => setSelectedReport(null)}
                style={{ border: 'none', background: 'none', cursor: 'pointer', fontSize: '1.5rem' }}
              >
                ×
              </button>
            </div>
            <div style={{ overflow: 'auto', maxHeight: 'calc(90vh - 100px)' }}>
              <img 
                src={`http://localhost:8080/api/view_report/${selectedReport.name}`} 
                alt={selectedReport.name}
                style={{ maxWidth: '100%' }}
              />
            </div>
          </div>
        </div>
      )}
    </div>
  );
};

export default ReportsPage;
